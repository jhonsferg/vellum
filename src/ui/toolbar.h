// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Toolbar with vector icons. */

#include <chrono>
#include <optional>

#include "ui/style.h"

class SkCanvas;

namespace vellum::render {
struct Theme;
}

namespace vellum::ui {

constexpr float kToolbarHeight = 42.0F;  ///< Height of the toolbar.

/// @brief Toolbar with vector icons, below the menu bar.
class Toolbar {
   public:
    /// @brief Tools of the bar.
    enum class Tool {
        Outline,
        Open,
        Print,
        Export,
        Search,
        ZoomOut,
        ZoomReset,
        ZoomIn,
        Theme,
        FullScreen
    };

    /// @brief State that changes how tools are drawn.
    struct State {
        bool outline = false;    ///< The side panel is open.
        int zoom_percent = 100;  ///< Zoom percentage.
    };

    /// @brief Draws the toolbar.
    void draw(SkCanvas* canvas, float width, const render::Theme& theme, const State& state) const;
    /// @brief Label of the tool under the mouse; drawn on top of everything.
    void draw_tooltip(SkCanvas* canvas, float width, const render::Theme& theme) const;
    /// @brief Tool under the point, if any.
    [[nodiscard]] static std::optional<Tool> hit(float x, float y, float width);
    /// @brief true if the tool under the mouse changed.
    bool hover(float x, float y, float width);
    /// @brief The pointer left the toolbar.
    void leave() { hover_.reset(); }
    /// @brief A label is waiting to appear or appearing.
    [[nodiscard]] bool animating() const;

   private:
    std::optional<Tool> hover_;
    std::chrono::steady_clock::time_point since_{};
};

}  // namespace vellum::ui
