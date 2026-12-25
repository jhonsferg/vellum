// SPDX-License-Identifier: MIT
#include "app/recent_files.h"

#include <algorithm>
#include <filesystem>
#include <sstream>
#include <system_error>
#include <toml++/toml.hpp>

#include "app/file_io.h"

namespace vellum::app {

void RecentFiles::load(const std::filesystem::path& file) {
    paths_.clear();
    std::string error;
    const auto text = read_text(file.string(), error);
    if (!text) {
        return;
    }
    try {
        const toml::table root = toml::parse(*text);
        if (const toml::array* list = root["files"].as_array()) {
            for (const toml::node& node : *list) {
                const std::string path = node.value_or(std::string());
                if (!path.empty() && paths_.size() < kMaxRecentFiles &&
                    std::ranges::find(paths_, path) == paths_.end()) {
                    paths_.push_back(path);
                }
            }
        }
    } catch (const toml::parse_error&) {
        // A damaged list starts over.
    }
}

bool RecentFiles::save(const std::filesystem::path& file) const {
    std::error_code error;
    std::filesystem::create_directories(file.parent_path(), error);
    if (error) {
        return false;
    }
    toml::array list;
    for (const std::string& path : paths_) {
        list.push_back(path);
    }
    std::ostringstream out;
    out << toml::table{{"files", std::move(list)}} << '\n';
    return write_atomic(file.string(), out.str(), false).empty();
}

void RecentFiles::add(const std::string& path) {
    // If it already exists, remove it to move it to the front.
    auto it = std::remove(paths_.begin(), paths_.end(), path);
    paths_.erase(it, paths_.end());

    paths_.insert(paths_.begin(), path);

    // Keep the limit.
    while (paths_.size() > kMaxRecentFiles) {
        paths_.pop_back();
    }
}

void RecentFiles::remove(const std::string& path) {
    auto it = std::remove(paths_.begin(), paths_.end(), path);
    paths_.erase(it, paths_.end());
}

}  // namespace vellum::app
