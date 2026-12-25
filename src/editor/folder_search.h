// SPDX-License-Identifier: MIT
/** @file
 *  @brief Search across the documents of a folder. */
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace vellum::editor {

/// @brief In-memory index of the documents of a folder.
class FolderIndex {
   public:
    /// @brief One match.
    struct Hit {
        std::filesystem::path path;  ///< File that contains it.
        size_t line = 1;             ///< Line number, from 1.
        size_t offset = 0;           ///< of the match, in the file
        size_t length = 0;           ///< Length of the match in bytes.
        size_t ordinal = 0;          ///< which match it is within its file
        std::string snippet;         ///< Trimmed line shown in the results.
    };

    // Reads the .md files of `root` and its subfolders (hidden ones excluded), with
    // size limits so that a huge folder does not block the window.
    void load(const std::filesystem::path& root);  ///< Reads the documents under `root`.
    /// @brief Matches of `query`, at most a given number.
    [[nodiscard]] std::vector<Hit> search(std::string_view query, size_t limit = 200) const;
    /// @brief Number of files read.
    [[nodiscard]] size_t files() const { return files_.size(); }

   private:
    struct File {
        std::filesystem::path path;
        std::string text;
    };
    std::vector<File> files_;
};

}  // namespace vellum::editor
