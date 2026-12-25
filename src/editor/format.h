// SPDX-License-Identifier: MIT
/** @file
 *  @brief Formatting commands of the editor: which range to replace and with what. */
#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace vellum::editor {

/// @brief Change produced by a formatting command.
struct FormatEdit {
    size_t from = 0;    ///< range of the text that is replaced
    size_t to = 0;      ///< End of the replaced range.
    std::string text;   ///< Replacement text.
    size_t anchor = 0;  ///< resulting selection, on the changed text
    size_t cursor = 0;  ///< Resulting cursor position.
};

/// @brief Adds or removes `marker` (bold, italic, code or strikethrough) around the selection,
/// or around the word under the cursor.
[[nodiscard]] FormatEdit toggle_wrap(std::string_view text, size_t from, size_t to,
                                     std::string_view marker);

/// @brief Line prefix that toggle_prefix() applies.
enum class LinePrefix { Heading, Bullet, Numbered, Task, Quote };

/// @brief Applies a prefix to the lines the selection touches. Headings go up
/// one level (# → ## → ### → none); other prefixes are toggled.
[[nodiscard]] FormatEdit toggle_prefix(std::string_view text, size_t from, size_t to,
                                       LinePrefix prefix);

/// @brief Inserts `before` + selection (or `sample`) + `after` as its own block,
/// with blank lines around, leaving the inner text selected.
[[nodiscard]] FormatEdit insert_block(std::string_view text, size_t from, size_t to,
                                      std::string_view before, std::string_view sample,
                                      std::string_view after);

/// @brief Builds "[selection](url)" with "url" selected.
[[nodiscard]] FormatEdit make_link(std::string_view text, size_t from, size_t to);

}  // namespace vellum::editor
