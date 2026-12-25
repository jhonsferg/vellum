// SPDX-License-Identifier: MIT
#include "app/recent_files.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace vellum::app {

std::string RecentFiles::config_path(const std::string& config_dir) {
    return config_dir + "/recent_files.txt";
}

void RecentFiles::load(const std::string& config_dir) {
    paths_.clear();

    std::ifstream file(config_path(config_dir));
    if (!file.is_open()) {
        return;
    }

    std::string line;
    while (std::getline(file, line)) {
        // Skip empty lines.
        if (line.empty()) {
            continue;
        }
        // Avoid duplicates on load.
        if (std::find(paths_.begin(), paths_.end(), line) == paths_.end()) {
            paths_.push_back(std::move(line));
        }
        if (paths_.size() >= kMaxRecentFiles) {
            break;
        }
    }
}

bool RecentFiles::save(const std::string& config_dir) const {
    std::error_code ec;
    std::filesystem::create_directories(config_dir, ec);
    if (ec) {
        return false;
    }

    std::ofstream file(config_path(config_dir));
    if (!file.is_open()) {
        return false;
    }

    for (const auto& path : paths_) {
        file << path << '\n';
    }
    return file.good();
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
