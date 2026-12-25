// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Recently opened files. */

#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace vellum::app {

/// @brief Persistent list of recently opened files (at most 10, no duplicates,
/// newest first), stored as TOML.
class RecentFiles {
   public:
    /// @brief Loads the list from disk; it stays empty if there is no file.
    void load(const std::filesystem::path& file);

    /// @brief Saves the list, creating the directory if needed.
    [[nodiscard]] bool save(const std::filesystem::path& file) const;

    /// @brief Registers a path as recent, moving it to the front if present and
    /// dropping the oldest one over the limit.
    void add(const std::string& path);

    /// @brief Removes a path from the list.
    void remove(const std::string& path);
    /// @brief Empties the list.
    void clear() { paths_.clear(); }

    /// @brief Paths, newest first.
    [[nodiscard]] const std::vector<std::string>& paths() const noexcept { return paths_; }

    /// @brief Whether the list is empty.
    [[nodiscard]] bool empty() const noexcept { return paths_.empty(); }

    /// @brief Number of paths.
    [[nodiscard]] size_t size() const noexcept { return paths_.size(); }

   private:
    std::vector<std::string> paths_;
    static constexpr size_t kMaxRecentFiles = 10;
};

}  // namespace vellum::app
