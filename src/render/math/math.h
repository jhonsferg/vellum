// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief LaTeX formulas. */

#include <optional>
#include <string_view>

#include "include/core/SkColor.h"
#include "include/core/SkPicture.h"

// LaTeX formulas, typeset by MicroTeX and drawn with Skia.
namespace vellum::render::math {

/// @brief A typeset formula.
struct Formula {
    sk_sp<SkPicture> picture;  ///< Recorded drawing.
    float width = 0.0F;        ///< Width.
    float height = 0.0F;       ///< Height.
    float baseline = 0.0F;     ///< distance from the top
};

/// @brief Typesets a formula. `display` uses the display style of "$$".
/// @return nullopt if it cannot be typeset (or support is not compiled in): the
/// code is then shown.
[[nodiscard]] std::optional<Formula> build(std::string_view tex, float size, SkColor color,
                                           bool display, float max_width);

}  // namespace vellum::render::math
