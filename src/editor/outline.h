// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Heading outline of a Markdown text. */

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace vellum::editor {

/// @brief One heading.
struct Heading {
    unsigned level = 1;  ///< Level, 1 to 6.
    std::string title;   ///< Title without markers.
    size_t offset = 0;   ///< start of its line in the text
};

/// @brief "#" headings of the source text, not counting those in code blocks.
[[nodiscard]] std::vector<Heading> outline(std::string_view text);

}  // namespace vellum::editor
