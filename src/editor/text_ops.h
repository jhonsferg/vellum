// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Editing operations on UTF-8 text. */

#include <cstddef>
#include <string>
#include <string_view>

#include "editor/search.h"

// Editing operations on UTF-8 text. Positions are bytes.
namespace vellum::editor {

/// @brief Start of the line that contains `pos`.
[[nodiscard]] size_t line_start(std::string_view text, size_t pos);
/// @brief End of the line that contains `pos`, before its newline.
[[nodiscard]] size_t line_end(std::string_view text, size_t pos);

/// @brief Start of the previous word / end of the next one (Ctrl+arrows).
[[nodiscard]] size_t word_left(std::string_view text, size_t pos);
[[nodiscard]] size_t word_right(std::string_view text, size_t pos);  ///< End of the next word.
/// @brief What a double click selects: a word, a run of spaces or of symbols.
[[nodiscard]] Range word_at(std::string_view text, size_t pos);

/// @brief Replacement of a range of the text.
struct Edit {
    Range range;       ///< range that is replaced
    std::string text;  ///< with this
};

/// @brief Indents (or unindents) the lines touched by [from, to).
[[nodiscard]] Edit indent_lines(std::string_view text, size_t from, size_t to, bool outdent);
/// @brief Whether the line at `pos` is a list item.
[[nodiscard]] bool is_list_line(std::string_view text, size_t pos);
/// @brief What Enter does at `pos`: a new line, continue the list or quote, or
/// end it if the item is empty.
[[nodiscard]] Edit newline_at(std::string_view text, size_t pos);

}  // namespace vellum::editor
