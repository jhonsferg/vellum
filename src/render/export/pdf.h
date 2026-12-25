// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief PDF export. */

#include <optional>
#include <string>

#include "vellum/mdcore.hpp"

namespace vellum::render {

/// @brief PDF document (A4, light theme, with links). Page breaks do not split
/// lines, rows or diagrams.
/// @return nullopt if it could not be generated.
[[nodiscard]] std::optional<std::string> export_pdf(const vellum::mdcore::Document& document,
                                                    const std::string& base_dir,
                                                    const std::string& title);

}  // namespace vellum::render
