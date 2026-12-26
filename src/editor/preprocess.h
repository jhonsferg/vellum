// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Source adjustments made before parsing for the preview. */

#include <string>
#include <string_view>

namespace vellum::editor {

/// @brief Adapts the text before it is parsed for the preview (the file is not
/// modified): the YAML front matter is shown as code and the "[^id]" footnotes
/// become numbered links with their list at the end.
[[nodiscard]] std::string preprocess(std::string_view source);

/// @brief The language of a file that holds code or data rather than Markdown,
/// judged by its extension ("toml", "cpp"...); empty for everything else.
[[nodiscard]] std::string_view code_language(std::string_view path);

/// @brief What the preview parses for the file at `path`: preprocess() of a
/// Markdown document, or the whole text as one code block.
[[nodiscard]] std::string preview_source(std::string_view source, std::string_view path);

/// @brief Title of the footnote list that is appended.
[[nodiscard]] std::string footnotes_title();

}  // namespace vellum::editor
