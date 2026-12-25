// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Loading and caching of images. */

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <list>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>

#include "include/core/SkData.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkImage.h"

namespace vellum::render {

/// @brief Availability of an image.
enum class ImageState {
    Ready,
    Loading,   // remote download in progress
    Disabled,  // remote, and remote loading is off
    Failed,
};

/// @brief Result of asking for an image.
struct ImageResult {
    ImageState state = ImageState::Failed;  ///< Whether it is ready, loading or unavailable.
    sk_sp<SkImage> image;                   ///< Bitmap, if ready.
    float width = 0.0F;                     ///< drawing size already fitted to the maximum width
    float height = 0.0F;                    ///< Drawing height.
};

/// @brief Cache of local and remote images (PNG, JPEG, WebP, GIF, BMP and SVG).
///
/// get() is called from the main thread only; downloads run on their own thread
/// and report through the callback of set_on_loaded().
class ImageStore {
   public:
    static ImageStore& instance();  ///< The shared instance.

    ImageStore(const ImageStore&) = delete;
    ImageStore& operator=(const ImageStore&) = delete;
    ~ImageStore();

    /// @brief `source` is the src of the document. `width`/`height` > 0 force a
    /// size (HTML attributes); the result never exceeds `max_width`.
    [[nodiscard]] ImageResult get(const std::string& source, const std::string& base_dir,
                                  float max_width, float width = 0.0F, float height = 0.0F);

    void set_remote_enabled(bool enabled);  ///< Allows or forbids downloads.
    /// @brief Whether downloads are allowed.
    [[nodiscard]] bool remote_enabled() const { return remote_enabled_; }
    /// @brief Invoked from the download thread. When this returns, the previous
    /// callback is no longer running and will not be called again.
    void set_on_loaded(std::function<void()> callback);
    /// @brief Waits until no download is left (tests and screenshots).
    void wait_idle();
    [[nodiscard]] bool busy();  ///< Whether a download is in progress.
    void clear();               ///< Empties the cache.
    /// @brief Forgets local images whose file changed, disappeared or appeared
    /// since it was requested. true if there was any.
    [[nodiscard]] bool refresh_local();
    /// @brief Bytes retained (encoded + rasterised).
    [[nodiscard]] size_t cached_bytes();
    [[nodiscard]] size_t entry_count();  ///< Number of cached images.

   private:
    struct Entry {
        ImageState state = ImageState::Loading;
        sk_sp<SkData> data;
        sk_sp<SkImage> image;  // bitmap, or SVG rasterised at `raster_width`
        float natural_width = 0.0F;
        float natural_height = 0.0F;
        float raster_width = 0.0F;
        float raster_height = 0.0F;
        bool svg = false;
        std::filesystem::file_time_type modified{};
        uint64_t used = 0;
    };

    ImageStore() = default;
    void decode(Entry& entry);
    void worker();
    void evict_locked(const std::string& keep);
    [[nodiscard]] size_t bytes_locked() const;

    std::mutex mutex_;
    std::mutex callback_mutex_;  // protects on_loaded_ and its execution
    std::condition_variable wake_;
    std::condition_variable idle_;
    std::unordered_map<std::string, Entry> entries_;
    std::deque<std::string> queue_;
    std::unordered_set<std::string> missing_;  // local paths that did not exist
    std::thread thread_;
    std::function<void()> on_loaded_;
    bool remote_enabled_ = false;
    bool stop_ = false;
    int in_flight_ = 0;
    uint64_t clock_ = 0;
};

/// @brief The image encoded in `data` (of any format vellum reads) as a PNG; "" if
/// it is not one.
[[nodiscard]] std::string to_png(const void* data, size_t size);

}  // namespace vellum::render
