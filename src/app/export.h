// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Export of a document to PDF or HTML. */

#include <string>
#include <string_view>

namespace vellum::app {

/// @brief Exports the Markdown `text` to `path`, as PDF or HTML depending on the
/// extension. `base_dir` resolves the images.
/// @return The error, or an empty string.
[[nodiscard]] std::string export_document(std::string_view text, const std::string& base_dir,
                                          const std::string& title, const std::string& path,
                                          bool remote_images);

}  // namespace vellum::app
