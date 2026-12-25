// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Mode switch, tab bar, status bar and notices. */

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "ui/style.h"
#include "ui/tab_layout.h"
#include "ui/toolbar.h"
#include "ui/view_mode.h"

class SkCanvas;

namespace vellum::render {
struct Theme;
}

namespace vellum::ui {

// Heights of the chrome areas (logical pixels).
constexpr float kMenubarHeight = 34.0F;    ///< Height of the menu bar.
constexpr float kTabBarHeight = 36.0F;     ///< Height of the tab bar.
constexpr float kStatusbarHeight = 26.0F;  ///< Height of the status bar.
/// @brief Where the tabs start.
constexpr float kTabsTop = kMenubarHeight + kToolbarHeight;

/// @brief Mode switch, tabs, status bar and notices.
class Chrome {
   public:
    void toggle_view_mode();  ///< Switches between preview and editor.
    /// @brief Current view mode.
    [[nodiscard]] ViewMode view_mode() const noexcept { return view_mode_; }

    /// @brief Segment of the mode switch.
    enum class Segment { Preview, Split, Edit };  ///< Segment of the mode switch.
    /// @brief Marks the split view as active.
    void set_split(bool split) { split_ = split; }

    /// @brief "View | Split | Editor", on the right of the toolbar.
    void draw_mode_switch(SkCanvas* canvas, float width, const render::Theme& theme) const;
    /// @brief The segment under the point, if any.
    [[nodiscard]] static std::optional<Segment> hit_test_mode(float x, float y, float width);

    /// @brief Tab bar (right below the menu bar). A name starting with "* " is an
    /// unsaved document.
    void draw_tab_bar(SkCanvas* canvas, float window_width, const render::Theme& theme,
                      const std::vector<std::string>& tab_names, size_t active_tab);

    /// @brief Bottom bar: `left` is a path, a link target or the zoom; `right`, the
    /// document figures.
    static void draw_statusbar(SkCanvas* canvas, float width, float height,
                               const render::Theme& theme, const std::string& left,
                               const std::string& right);

    /// @brief Transient notice, centred above the status bar.
    static void draw_toast(SkCanvas* canvas, float width, float height, const render::Theme& theme,
                           const std::string& message, const Fade& fade);

    /// @brief What part of the tab bar is under the point, using the geometry of
    /// the last drawing.
    struct TabHit {
        /// @brief Part of the tab bar.
        enum class Part { None, Tab, Close, NewTab };    ///< Part of the tab bar.
        Part part = Part::None;                          ///< Which part.
        size_t index = SIZE_MAX;                         ///< Tab index, if it applies.
        bool operator==(const TabHit&) const = default;  ///< Field by field equality.
    };
    /// @brief Part of the tab bar under the point.
    [[nodiscard]] TabHit hit_test_tabs(float x, float y) const;
    /// @brief Position of a visible tab in the last drawing.
    [[nodiscard]] std::optional<TabSpan> tab_span(size_t index) const {
        for (const TabSpan& span : tabs_.tabs) {
            if (span.index == index) {
                return span;
            }
        }
        return std::nullopt;
    }

    /// @brief Tab under the pointer. true if it changed and a redraw is needed.
    bool set_hover_tab(TabHit hit) {
        const bool changed = !(hit == hover_tab_);
        hover_tab_ = hit;
        return changed;
    }

   private:
    ViewMode view_mode_ = ViewMode::Preview;
    bool split_ = false;
    TabHit hover_tab_;
    TabLayout tabs_;
};

}  // namespace vellum::ui
