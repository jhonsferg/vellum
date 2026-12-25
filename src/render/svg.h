// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief SVG measuring and rasterising. */

#include <optional>

#include "include/core/SkData.h"
#include "include/core/SkImage.h"
#include "include/core/SkSize.h"

// The only place that touches the Skia SVG module. SVGs cannot load files or
// URLs.
namespace vellum::render::svg {

/// @brief Natural size, or nothing if it is not a valid SVG.
[[nodiscard]] std::optional<SkSize> measure(const SkData& data);
/// @brief Draws the SVG of size `natural` into a `width`×`height` bitmap.
[[nodiscard]] sk_sp<SkImage> rasterize(const SkData& data, SkSize natural, float width,
                                       float height);

}  // namespace vellum::render::svg
