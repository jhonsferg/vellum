// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Shared font resources. */

#include <string>

#include "include/core/SkFont.h"
#include "include/core/SkFontMgr.h"
#include "modules/skparagraph/include/FontCollection.h"
#include "modules/skunicode/include/SkUnicode.h"

// Text resources shared by the whole process. Creating a font manager is
// expensive and retains memory, so there is only one.
namespace vellum::render {

/// @brief Font manager shared by the process.
[[nodiscard]] const sk_sp<SkFontMgr>& shared_font_manager();
/// @brief Font collection used by SkParagraph.
[[nodiscard]] const sk_sp<skia::textlayout::FontCollection>& shared_font_collection();
[[nodiscard]] const sk_sp<SkUnicode>& shared_unicode();  ///< Unicode services for text layout.
/// @brief Families shipped with vellum.
[[nodiscard]] const std::string& preferred_sans();
[[nodiscard]] const std::string& preferred_mono();   ///< Monospaced family shipped with vellum.
[[nodiscard]] const std::string& preferred_serif();  ///< Serif family shipped with vellum.
/// @brief Font of a given family.
[[nodiscard]] SkFont family_font(const std::string& family, float size);
/// @brief Interface font; `strong` for titles and the active option.
[[nodiscard]] SkFont ui_font(float size, bool strong = false);

}  // namespace vellum::render
