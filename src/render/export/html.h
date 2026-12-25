// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief HTML export. */

#include <optional>
#include <string>
#include <string_view>

namespace vellum::render {

/// @brief Single-file HTML page: diagrams and formulas as SVG, local images
/// embedded and no script at all. `source` is the preprocessed Markdown.
/// @return nullopt if it could not be converted.
[[nodiscard]] std::optional<std::string> export_html(std::string_view source,
                                                     const std::string& base_dir,
                                                     const std::string& title, bool remote_images);

}  // namespace vellum::render
