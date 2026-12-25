// SPDX-License-Identifier: MIT
#include "editor/folder_search.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <system_error>

#include "editor/search.h"
#include "editor/text_ops.h"

namespace vellum::editor {

namespace fs = std::filesystem;

namespace {

constexpr size_t kMaxFiles = 2000;
constexpr size_t kMaxVisited = 20000;
constexpr size_t kMaxFile = 2U * 1024U * 1024U;
constexpr size_t kMaxTotal = 32U * 1024U * 1024U;
constexpr size_t kSnippet = 90;

bool markdown(const fs::path& path) {
    std::string extension = path.extension().string();
    std::ranges::transform(extension, extension.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return extension == ".md" || extension == ".markdown" || extension == ".mdown";
}

bool continuation(char c) { return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U; }

// The line of the match, trimmed around it without splitting characters.
std::string snippet_of(std::string_view text, size_t from) {
    size_t start = line_start(text, from);
    const size_t end = line_end(text, from);
    start += std::min(text.substr(start, end - start).find_first_not_of(" \t"), from - start);
    if (from - start > kSnippet / 2) {
        start = from - (kSnippet / 2);
        while (start < from && continuation(text[start])) {
            ++start;
        }
    }
    size_t stop = std::min(end, start + kSnippet);
    while (stop < end && continuation(text[stop])) {
        ++stop;
    }
    return std::string(text.substr(start, stop - start));
}

}  // namespace

void FolderIndex::load(const fs::path& root) {
    files_.clear();
    size_t total = 0;
    size_t visited = 0;
    std::error_code error;
    fs::recursive_directory_iterator it(root, fs::directory_options::skip_permission_denied, error);
    for (; !error && it != fs::recursive_directory_iterator(); it.increment(error)) {
        if (++visited > kMaxVisited || files_.size() >= kMaxFiles || total >= kMaxTotal) {
            break;
        }
        std::error_code ignored;
        const std::string name = it->path().filename().string();
        if (it->is_directory(ignored)) {
            if (name.starts_with('.') || name == "node_modules" || it.depth() >= 8) {
                it.disable_recursion_pending();
            }
            continue;
        }
        if (name.starts_with('.') || !markdown(it->path()) || !it->is_regular_file(ignored) ||
            it->file_size(ignored) > kMaxFile) {
            continue;
        }
        std::ifstream file(it->path(), std::ios::binary);
        std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        total += text.size();
        files_.push_back({it->path(), std::move(text)});
    }
    std::ranges::sort(files_, {}, &File::path);
}

std::vector<FolderIndex::Hit> FolderIndex::search(std::string_view query, size_t limit) const {
    std::vector<Hit> hits;
    if (query.size() < 2) {
        return hits;
    }
    for (const File& file : files_) {
        const std::vector<Range> found = find_all(file.text, query, limit);
        size_t line = 1;
        size_t counted = 0;
        size_t last_line = 0;
        for (size_t i = 0; i < found.size() && hits.size() < limit; ++i) {
            line += static_cast<size_t>(std::ranges::count(
                std::string_view(file.text).substr(counted, found[i].start - counted), '\n'));
            counted = found[i].start;
            // One entry per line.
            if (line == last_line) {
                continue;
            }
            last_line = line;
            hits.push_back({file.path, line, found[i].start, found[i].end - found[i].start, i,
                            snippet_of(file.text, found[i].start)});
        }
        if (hits.size() >= limit) {
            break;
        }
    }
    return hits;
}

}  // namespace vellum::editor
