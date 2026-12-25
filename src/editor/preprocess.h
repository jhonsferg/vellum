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

/// @brief Title of the footnote list that is appended.
[[nodiscard]] std::string footnotes_title();

}  // namespace vellum::editor
