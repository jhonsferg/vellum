// SPDX-License-Identifier: MIT
#include "app/links.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <string_view>

#include "render/uri.h"

namespace vellum::app {

namespace {

namespace fs = std::filesystem;
namespace uri = render::uri;

std::string lower(std::string text) {
    std::ranges::transform(text, text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text;
}

template <size_t N>
bool one_of(const std::string& value, const std::array<std::string_view, N>& list) {
    return std::ranges::find(list, value) != list.end();
}

constexpr std::array<std::string_view, 6> kDocuments = {".md",  ".markdown", ".mdown",
                                                        ".mkd", ".mdx",      ".txt"};
constexpr std::array<std::string_view, 16> kPassive = {
    ".png",  ".jpg", ".jpeg", ".gif", ".webp", ".bmp", ".pdf",  ".mp4",
    ".webm", ".mp3", ".ogg",  ".wav", ".csv",  ".log", ".json", ".toml"};

LinkTarget local(const fs::path& path, std::string anchor) {
    std::error_code error;
    if (fs::is_directory(path, error)) {
        for (const char* name : {"README.md", "readme.md", "index.md"}) {
            if (fs::is_regular_file(path / name, error)) {
                return {LinkTarget::Kind::Directory, (path / name).string(), std::move(anchor)};
            }
        }
        return {};
    }
    if (!fs::is_regular_file(path, error)) {
        return {};
    }
    const std::string extension = lower(path.extension().string());
    const std::string name = lower(path.filename().string());
    if (one_of(extension, kDocuments) || name == "license" || name == "readme" ||
        name == "changelog") {
        return {LinkTarget::Kind::Document, path.string(), std::move(anchor)};
    }
    if (one_of(extension, kPassive)) {
        return {LinkTarget::Kind::External, path.string(), {}};
    }
    return {};
}

}  // namespace

LinkTarget resolve_link(const std::string& url, const std::string& base_dir) {
    if (url.empty()) {
        return {};
    }
    if (url.front() == '#') {
        return {LinkTarget::Kind::Anchor, uri::percent_decode(url.substr(1)), {}};
    }
    const std::string scheme = uri::scheme(url);
    if (scheme == "http" || scheme == "https" || scheme == "mailto") {
        return {LinkTarget::Kind::Web, url, {}};
    }
    if (url.starts_with("//")) {
        return {LinkTarget::Kind::Web, "https:" + url, {}};
    }
    const fs::path path = uri::local_path(url, base_dir);
    if (path.empty()) {
        return {};
    }
    const size_t hash = url.find('#');
    return local(path, hash == std::string::npos ? std::string()
                                                 : uri::percent_decode(url.substr(hash + 1)));
}

std::string file_url(const std::string& path) {
#ifdef _WIN32
    // Windows opens the path itself, accents and spaces included; a file:// URL would
    // have to spell drives and network names its own way.
    return path;
#else
    static constexpr char kHex[] = "0123456789ABCDEF";
    std::string out = "file://";
    for (const char c : path) {
        const auto byte = static_cast<unsigned char>(c);
        if (std::isalnum(byte) != 0 ||
            std::string_view("/-_.~").find(c) != std::string_view::npos) {
            out.push_back(c);
        } else {
            out += {'%', kHex[byte >> 4], kHex[byte & 0xF]};
        }
    }
    return out;
#endif
}

}  // namespace vellum::app
