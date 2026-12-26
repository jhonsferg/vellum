// SPDX-License-Identifier: MIT
/** @file
 *  @brief Shared pieces of the interface look: text, floating panels, highlights
 *  and animated appearances. */
#pragma once

#include <chrono>
#include <string_view>

#include "include/core/SkColor.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"

class SkCanvas;
class SkFont;

namespace vellum::render {
struct Theme;
}

namespace vellum::ui {

constexpr float kPanelRadius = 10.0F;  ///< Corner radius of floating panels.
constexpr float kItemRadius = 6.0F;    ///< Corner radius of list items.

[[nodiscard]] SkPaint fill(SkColor color);                        ///< Fill paint of a colour.
[[nodiscard]] SkPaint stroke(SkColor color, float width = 1.0F);  ///< Stroke paint of a colour.
[[nodiscard]] float text_width(const SkFont& font, std::string_view text);  ///< Width of a text.
/// @brief Draws a line of text.
void text(SkCanvas* canvas, std::string_view value, float x, float baseline, const SkFont& font,
          SkColor color);
/// @brief Baseline that leaves the capitals centred on `center`.
[[nodiscard]] float centered_baseline(const SkFont& font, float center);

/// @brief Floating surface: soft shadow, background and thin border.
void panel(SkCanvas* canvas, const SkRect& box, const render::Theme& theme,
           float radius = kPanelRadius);
/// @brief Draws the highlight of an item.
void highlight(SkCanvas* canvas, const SkRect& box, SkColor color, float radius = kItemRadius);

/// @brief Where a text field is being written, for input methods.
struct TextSpot {
    SkRect field = SkRect::MakeEmpty();  ///< The line being written.
    float caret = 0.0F;                  ///< Distance from its left to the cursor.
};

/// @brief Appearance of a floating element.
class Fade {
   public:
    /// @brief Restarts the animation.
    void start() { started_ = Clock::now(); }
    /// @brief 0..1, slowing down at the end.
    [[nodiscard]] float progress() const;
    /// @brief Whether the animation is still running.
    [[nodiscard]] bool running() const { return progress() < 1.0F; }

   private:
    using Clock = std::chrono::steady_clock;
    Clock::time_point started_{};
};

/// @brief Draws what follows, up to restore(), half appeared: transparent and a
/// few pixels above its place.
void begin_fade(SkCanvas* canvas, const SkRect& bounds, const Fade& fade);

}  // namespace vellum::ui
