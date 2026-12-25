// SPDX-License-Identifier: MIT
/** @file
 *  @brief Folder tree: subfolders and Markdown documents. Only what is expanded
 *  is read from disk. */
#pragma once

#include <cstddef>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace vellum::app {

/// @brief Tree of a folder as a flat list of visible rows.
class FileTree {
   public:
    /// @brief One visible row.
    struct Row {
        std::string name;        ///< File or folder name.
        std::string path;        ///< Full path.
        unsigned depth = 0;      ///< Indentation level.
        bool directory = false;  ///< Whether it is a folder.
        bool open = false;       ///< Whether the folder is expanded.
        bool parent = false;     ///< the row that goes up one level
    };
    // No more than this is listed: nobody walks thousands of entries by hand.
    static constexpr size_t kMaxRows = 2000;  ///< Most rows that are listed.

    void set_root(const std::string& directory);  ///< Shows another root folder.
    /// @brief Root folder of the tree.
    [[nodiscard]] const std::string& root() const { return root_; }
    void toggle(const std::string& directory);  ///< Expands or collapses a folder.
    /// @brief Expands what is needed for `file` to be visible; if it lies outside
    /// the root, its folder becomes the root.
    void reveal(const std::string& file);
    /// @brief Reads the disk again.
    void refresh();
    /// @brief Visible rows, top to bottom.
    [[nodiscard]] const std::vector<Row>& rows() const { return rows_; }
    /// @brief Changes every time the rows change.
    [[nodiscard]] uint64_t revision() const { return revision_; }

    /// @brief Whether the file name is that of a Markdown document.
    [[nodiscard]] static bool is_markdown(const std::string& name);

   private:
    void list(const std::string& directory, unsigned depth);

    std::string root_;
    std::set<std::string> open_;
    std::vector<Row> rows_;
    uint64_t revision_ = 0;
};

}  // namespace vellum::app
