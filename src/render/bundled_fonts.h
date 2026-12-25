// SPDX-License-Identifier: MIT
/** @file
 *  @brief The fonts shipped with vellum, ahead of the system ones. */
#pragma once

#include <filesystem>

#include "include/core/SkFontMgr.h"

namespace vellum::render {

/// @brief Where they are: next to the executable, installed or in the source tree.
[[nodiscard]] const std::filesystem::path& bundled_fonts_folder();

/// @brief Resolves the bundled families (and generic names) with their files.
/// Anything else, and the scripts they do not cover, is asked of `system`.
[[nodiscard]] sk_sp<SkFontMgr> with_bundled_fonts(sk_sp<SkFontMgr> system);

}  // namespace vellum::render
