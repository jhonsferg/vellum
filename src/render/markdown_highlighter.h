// SPDX-License-Identifier: MIT
/** @file
 *  @brief Markdown highlighting for the editor, line by line. */
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "render/syntax_highlighter.h"

namespace vellum::render {

/// @brief Kind of Markdown span.
enum class MarkdownStyle {
    Plain,
    Heading,
    Marker,  // bullets, numbers, rules, boxes
    Bold,
    Italic,
    Code,
    LinkText,
    Url,
    Quote,
    Html,
    Comment,
    Fence,   // the ``` line and the language name
    Source,  // code of a block; `syntax` says what it is
};

/// @brief A styled span of a line.
struct MarkdownSpan {
    size_t offset = 0;                                ///< First byte.
    size_t length = 0;                                ///< Length in bytes.
    MarkdownStyle style = MarkdownStyle::Plain;       ///< Markdown style.
    SyntaxTokenType syntax = SyntaxTokenType::Plain;  ///< Code token kind, inside code blocks.
};

/// @brief What a line inherits from the previous ones.
struct MarkdownState {
    char fence = '\0';          ///< '`' or '~' inside a code block
    size_t fence_length = 0;    ///< Length of the fence that opened the block.
    std::string language;       ///< Language of the block.
    bool comment = false;       ///< inside <!-- -->
    bool front_matter = false;  ///< Inside the YAML front matter.
    int quote = 0;              ///< Quote depth of the open code block.
    size_t list = 0;            ///< Column of the content of the current list item, or 0.
    bool operator==(const MarkdownState&) const = default;  ///< Field by field equality.
};

/// @brief Length of the "> " marks at the start of a line.
/// @param line Line to look at.
/// @param most Most quote levels to take.
/// @param[out] depth Levels found.
[[nodiscard]] size_t quote_prefix(std::string_view line, int most, int& depth);

/// @brief State the next line starts with.
[[nodiscard]] MarkdownState advance_markdown(std::string_view line, MarkdownState state,
                                             bool first_line);

/// @brief Spans with a style of their own, sorted and non-overlapping; the rest
/// is plain text.
[[nodiscard]] std::vector<MarkdownSpan> highlight_markdown(std::string_view line,
                                                           const MarkdownState& state,
                                                           bool first_line);

}  // namespace vellum::render
