// SPDX-License-Identifier: MIT
#include "render/image_store.h"

#include <curl/curl.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string_view>

#include "include/encode/SkPngEncoder.h"
#include "render/fonts.h"
#include "render/svg.h"
#include "render/uri.h"

namespace vellum::render {

namespace {

// Copied, not mapped: on Windows a mapped file cannot be overwritten, and the
// images of an open document must stay editable.
sk_sp<SkData> read_file(const std::string& path) {
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    const std::string bytes(std::istreambuf_iterator<char>(file), {});
    return file ? SkData::MakeWithCopy(bytes.data(), bytes.size()) : nullptr;
}

constexpr size_t kMaxDownload = 8U * 1024U * 1024U;
constexpr size_t kMaxCache = 128U * 1024U * 1024U;
constexpr float kMaxPixels = 16.0F * 1024.0F * 1024.0F;

std::atomic<bool> g_abort_transfers{false};

bool looks_like_svg(const SkData& data) {
    const std::string_view head(static_cast<const char*>(data.data()),
                                std::min<size_t>(data.size(), 1024));
    return head.find("<svg") != std::string_view::npos;
}

size_t append_body(char* data, size_t size, size_t count, void* user) {
    auto* body = static_cast<std::string*>(user);
    const size_t bytes = size * count;
    if (body->size() + bytes > kMaxDownload) {
        return 0;  // aborts the transfer
    }
    body->append(data, bytes);
    return bytes;
}

int check_abort(void* /*user*/, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
    return g_abort_transfers.load() ? 1 : 0;
}

sk_sp<SkData> download(const std::string& url) {
    const std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> handle(curl_easy_init(),
                                                                     curl_easy_cleanup);
    CURL* const curl = handle.get();
    if (curl == nullptr) {
        return nullptr;
    }
    std::string body;
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(curl, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(curl, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, "vellum/0.1");
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, append_body);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &body);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, check_abort);
    const CURLcode code = curl_easy_perform(curl);
    if (code != CURLE_OK || body.empty()) {
        return nullptr;
    }
    return SkData::MakeWithCopy(body.data(), body.size());
}

}  // namespace

ImageStore& ImageStore::instance() {
    // The fonts are created first, so that they are destroyed afterwards.
    (void)shared_font_manager();
    static ImageStore store;
    return store;
}

ImageStore::~ImageStore() {
    g_abort_transfers = true;
    {
        const std::scoped_lock lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    if (thread_.joinable()) {
        thread_.join();
    }
}

void ImageStore::set_remote_enabled(bool enabled) {
    const std::scoped_lock lock(mutex_);
    remote_enabled_ = enabled;
}

void ImageStore::set_on_loaded(std::function<void()> callback) {
    const std::scoped_lock lock(callback_mutex_);
    on_loaded_ = std::move(callback);
}

void ImageStore::wait_idle() {
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this] { return queue_.empty() && in_flight_ == 0; });
}

bool ImageStore::busy() {
    const std::scoped_lock lock(mutex_);
    return !queue_.empty() || in_flight_ > 0;
}

void ImageStore::clear() {
    wait_idle();
    const std::scoped_lock lock(mutex_);
    entries_.clear();
    missing_.clear();
}

bool ImageStore::refresh_local() {
    const std::scoped_lock lock(mutex_);
    std::error_code error;
    size_t changed = std::erase_if(
        missing_, [&](const std::string& path) { return std::filesystem::exists(path, error); });
    changed += std::erase_if(entries_, [&](const auto& item) {
        const auto& [key, entry] = item;
        if (uri::is_remote(key)) {
            return false;
        }
        const auto modified = std::filesystem::last_write_time(key, error);
        return error || modified != entry.modified;
    });
    return changed > 0;
}

size_t ImageStore::bytes_locked() const {
    size_t total = 0;
    for (const auto& [key, entry] : entries_) {
        total += entry.data ? entry.data->size() : 0;
        total += entry.image ? entry.image->imageInfo().computeMinByteSize() : 0;
    }
    return total;
}

size_t ImageStore::cached_bytes() {
    const std::scoped_lock lock(mutex_);
    return bytes_locked();
}

size_t ImageStore::entry_count() {
    const std::scoped_lock lock(mutex_);
    return entries_.size();
}

// Discards the least used entries until back under the limit.
void ImageStore::evict_locked(const std::string& keep) {
    while (bytes_locked() > kMaxCache) {
        auto oldest = entries_.end();
        for (auto it = entries_.begin(); it != entries_.end(); ++it) {
            if (it->first != keep && it->second.state != ImageState::Loading &&
                (oldest == entries_.end() || it->second.used < oldest->second.used)) {
                oldest = it;
            }
        }
        if (oldest == entries_.end()) {
            return;
        }
        entries_.erase(oldest);
    }
}

// Obtains the natural size (and the SkImage if it is a bitmap).
void ImageStore::decode(Entry& entry) {
    entry.state = ImageState::Failed;
    if (!entry.data) {
        return;
    }
    if (looks_like_svg(*entry.data)) {
        const std::optional<SkSize> size = svg::measure(*entry.data);
        if (!size) {
            return;
        }
        entry.svg = true;
        entry.natural_width = size->width();
        entry.natural_height = size->height();
    } else {
        entry.image = SkImages::DeferredFromEncodedData(entry.data);
        if (!entry.image) {
            return;
        }
        entry.natural_width = static_cast<float>(entry.image->width());
        entry.natural_height = static_cast<float>(entry.image->height());
    }
    if (entry.natural_width >= 1.0F && entry.natural_height >= 1.0F &&
        entry.natural_width * entry.natural_height <= kMaxPixels) {
        entry.state = ImageState::Ready;
    }
}

ImageResult ImageStore::get(const std::string& source, const std::string& base_dir, float max_width,
                            float width, float height) {
    const bool remote = uri::is_remote(source);
    std::string key = source;
    std::filesystem::file_time_type modified{};
    if (!remote) {
        const std::filesystem::path path = uri::local_path(source, base_dir);
        std::error_code error;
        if (path.empty()) {
            return {};
        }
        if (!std::filesystem::exists(path, error)) {
            const std::scoped_lock lock(mutex_);
            missing_.insert(path.string());
            return {};
        }
        if (!std::filesystem::is_regular_file(path, error) ||
            std::filesystem::file_size(path, error) > kMaxDownload) {
            return {};
        }
        key = path.string();
        modified = std::filesystem::last_write_time(path, error);
    }

    std::unique_lock lock(mutex_);
    if (remote && !remote_enabled_) {
        return {ImageState::Disabled, nullptr, 0.0F, 0.0F};
    }
    auto found = entries_.find(key);
    if (found != entries_.end() && !remote && found->second.modified != modified) {
        entries_.erase(found);
        found = entries_.end();
    }
    if (found == entries_.end()) {
        Entry entry;
        entry.modified = modified;
        if (remote) {
            queue_.push_back(key);
            if (!thread_.joinable()) {
                thread_ = std::thread([this] { worker(); });
            }
        } else {
            entry.data = read_file(key);
            decode(entry);
        }
        found = entries_.emplace(key, std::move(entry)).first;
        wake_.notify_one();
    }
    Entry& entry = found->second;
    entry.used = ++clock_;
    if (entry.state == ImageState::Loading) {
        return {ImageState::Loading, nullptr, 0.0F, 0.0F};
    }
    // Downloads are decoded here, on the main thread.
    if (entry.data && !entry.image && !entry.svg && entry.state == ImageState::Ready) {
        decode(entry);
    }
    if (entry.state != ImageState::Ready) {
        return {};
    }

    float draw_w = width > 0.0F ? width : entry.natural_width;
    float draw_h = height > 0.0F ? height : entry.natural_height * draw_w / entry.natural_width;
    if (width <= 0.0F && height > 0.0F) {
        draw_w = entry.natural_width * height / entry.natural_height;
    }
    if (draw_w > max_width) {
        draw_h *= max_width / draw_w;
        draw_w = max_width;
    }
    draw_w = std::max(draw_w, 1.0F);
    draw_h = std::clamp(draw_h, 1.0F, 8192.0F);

    if (entry.svg &&
        (!entry.image || entry.raster_width != draw_w || entry.raster_height != draw_h)) {
        entry.image = svg::rasterize(
            *entry.data, SkSize::Make(entry.natural_width, entry.natural_height), draw_w, draw_h);
        if (!entry.image) {
            return {};
        }
        entry.raster_width = draw_w;
        entry.raster_height = draw_h;
    }

    ImageResult result{ImageState::Ready, entry.image, draw_w, draw_h};
    evict_locked(key);
    return result;
}

void ImageStore::worker() {
    std::unique_lock lock(mutex_);
    while (true) {
        wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
        if (stop_) {
            return;
        }
        const std::string url = queue_.front();
        queue_.pop_front();
        ++in_flight_;
        lock.unlock();
        sk_sp<SkData> data = download(url);
        lock.lock();
        if (const auto found = entries_.find(url); found != entries_.end()) {
            found->second.data = data;
            found->second.state = data ? ImageState::Ready : ImageState::Failed;
        }
        lock.unlock();
        {
            const std::scoped_lock callback_lock(callback_mutex_);
            if (on_loaded_) {
                on_loaded_();
            }
        }
        lock.lock();
        --in_flight_;
        idle_.notify_all();
    }
}

std::string to_png(const void* data, size_t size) {
    const sk_sp<SkImage> image =
        SkImages::DeferredFromEncodedData(SkData::MakeWithCopy(data, size));
    if (!image ||
        static_cast<float>(image->width()) * static_cast<float>(image->height()) > kMaxPixels) {
        return {};
    }
    const sk_sp<SkData> png = SkPngEncoder::Encode(nullptr, image.get(), {});
    return png ? std::string(static_cast<const char*>(png->data()), png->size()) : std::string();
}

}  // namespace vellum::render
