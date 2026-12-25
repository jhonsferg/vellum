// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Right-click menu. */

#include <string>
#include <vector>

#include "ui/style.h"

class SkCanvas;

namespace vellum::render {
struct Theme;
}

namespace vellum::ui {

/// @brief Simple pop-up menu (right click). Window coordinates.
class ContextMenu {
   public:
    /// @brief One entry.
    struct Item {
        int id = 0;                 ///< Value returned when chosen.
        std::string label;          ///< Text.
        bool enabled = true;        ///< Whether it can be chosen.
        std::string shortcut = {};  ///< Keyboard shortcut shown.
        bool separator = false;     ///< Whether it is a separator line.
    };

    /// @brief A separator.
    [[nodiscard]] static Item line() { return {-1, {}, false, {}, true}; }

    /// @brief Places the menu at (x, y) without leaving the window.
    void open(float x, float y, std::vector<Item> items, float window_width, float window_height);
    /// @brief Closes the menu.
    void close() { items_.clear(); }
    /// @brief Whether it is open.
    [[nodiscard]] bool visible() const { return !items_.empty(); }
    /// @brief Id of the item that can be activated under the point, or -1.
    [[nodiscard]] int hit(float x, float y) const;
    /// @brief true if the highlight changed.
    bool hover(float x, float y);
    void draw(SkCanvas* canvas, const render::Theme& theme) const;  ///< Draws the menu.
    /// @brief Whether it is still appearing.
    [[nodiscard]] bool animating() const { return visible() && fade_.running(); }

   private:
    [[nodiscard]] float height() const;

    std::vector<Item> items_;
    float x_ = 0.0F;
    float y_ = 0.0F;
    float width_ = 0.0F;
    int hover_ = -1;
    Fade fade_;
};

}  // namespace vellum::ui
