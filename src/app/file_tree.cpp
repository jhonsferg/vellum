// SPDX-License-Identifier: MIT
#include "app/file_tree.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace vellum::app {

namespace fs = std::filesystem;

namespace {

std::string lowered(std::string text) {
    for (char& c : text) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return text;
}

}  // namespace

bool FileTree::is_markdown(const std::string& name) {
    const std::string extension = lowered(fs::path(name).extension().string());
    return extension == ".md" || extension == ".markdown" || extension == ".mdown" ||
           extension == ".mkd";
}

void FileTree::set_root(const std::string& directory) {
    root_ = fs::path(directory).lexically_normal().string();
    // No trailing separator, except in a root ("/", "C:\"), where it is the path.
    if (fs::path(root_).has_relative_path() &&
        (root_.back() == '/' || root_.back() == fs::path::preferred_separator)) {
        root_.pop_back();
    }
    refresh();
}

void FileTree::toggle(const std::string& directory) {
    if (open_.erase(directory) == 0) {
        open_.insert(directory);
    }
    refresh();
}

void FileTree::reveal(const std::string& file) {
    const fs::path target = fs::path(file).lexically_normal();
    const fs::path inside = target.lexically_relative(root_);
    if (root_.empty() || inside.empty() || *inside.begin() == "..") {
        set_root(target.parent_path().string());
        return;
    }
    fs::path at = root_;
    bool changed = false;
    for (const fs::path& part : inside.parent_path()) {
        at /= part;
        changed = open_.insert(at.string()).second || changed;
    }
    if (changed) {
        refresh();
    }
}

void FileTree::refresh() {
    rows_.clear();
    ++revision_;
    if (root_.empty()) {
        return;
    }
    const fs::path root(root_);
    if (root.has_parent_path() && root.parent_path() != root) {
        rows_.push_back({"..", root.parent_path().string(), 0, true, false, true});
    }
    list(root_, 0);
}

void FileTree::list(const std::string& directory, unsigned depth) {
    std::vector<Row> found;
    std::error_code error;
    // Broken links and entries without permission are skipped without stopping.
    fs::directory_iterator it(directory, fs::directory_options::skip_permission_denied, error);
    for (const fs::directory_iterator end; !error && it != end && found.size() < kMaxRows;
         it.increment(error)) {
        const std::string name = it->path().filename().string();
        std::error_code ignored;
        const bool is_directory = it->is_directory(ignored);
        if (name.starts_with('.') || (!is_directory && !is_markdown(name))) {
            continue;
        }
        found.push_back({name, it->path().string(), depth, is_directory, false, false});
    }
    std::ranges::sort(found, [](const Row& a, const Row& b) {
        return a.directory != b.directory ? a.directory : lowered(a.name) < lowered(b.name);
    });
    for (Row& row : found) {
        if (rows_.size() >= kMaxRows) {
            return;
        }
        row.open = row.directory && open_.contains(row.path);
        const bool expand = row.open;
        const std::string path = row.path;
        rows_.push_back(std::move(row));
        // The depth bounds symbolic link loops.
        if (expand && depth < 32) {
            list(path, depth + 1);
        }
    }
}

}  // namespace vellum::app
