// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Distribution of the tab bar. */

#include <algorithm>
#include <cstddef>
#include <numeric>
#include <vector>

namespace vellum::ui {

constexpr float kTabMinWidth = 96.0F;   ///< Narrowest tab.
constexpr float kTabMaxWidth = 220.0F;  ///< Widest tab.
constexpr float kTabLeft = 8.0F;        ///< Space before the first tab.
constexpr float kTabGap = 2.0F;         ///< Space between tabs.
constexpr float kNewTabWidth = 30.0F;   ///< "+" button

/// @brief Place of one visible tab.
struct TabSpan {
    size_t index = 0;    ///< Tab index.
    float x = 0.0F;      ///< Left edge.
    float width = 0.0F;  ///< Width.
};

/// @brief Result of laying out the bar.
struct TabLayout {
    std::vector<TabSpan> tabs;   ///< visible ones only
    float new_tab_x = -1000.0F;  ///< off screen until the first layout
    size_t first = 0;            ///< first visible
};

/// @brief Lays out the tab bar.
///
/// Each tab asks for its natural width. If they do not fit, all shrink down to
/// the minimum and, if there are still too many, the strip scrolls to keep the
/// active one visible. `first` is the first visible tab so far.
inline TabLayout layout_tabs(std::vector<float> widths, float window_width, size_t active,
                             size_t first) {
    TabLayout layout;
    const size_t count = widths.size();
    const float room = std::max(window_width - kTabLeft - kNewTabWidth - 4.0F, kTabMinWidth);
    for (float& width : widths) {
        width = std::clamp(width, kTabMinWidth, kTabMaxWidth);
    }
    const float total =
        std::accumulate(widths.begin(), widths.end(), 0.0F) + (kTabGap * static_cast<float>(count));
    if (total > room && count > 0) {
        const float share = (room / static_cast<float>(count)) - kTabGap;
        for (float& width : widths) {
            width = std::max(std::min(width, share), kTabMinWidth);
        }
    }
    // Width taken by tabs [from, to].
    const auto span = [&](size_t from, size_t to) {
        float sum = 0.0F;
        for (size_t i = from; i <= to; ++i) {
            sum += widths[i] + kTabGap;
        }
        return sum;
    };
    first = count == 0 ? 0 : std::min({first, active, count - 1});
    while (first < active && active < count && span(first, active) > room) {
        ++first;
    }
    // No gap at the end if tabs have been closed.
    while (first > 0 && span(first - 1, count - 1) <= room) {
        --first;
    }
    layout.first = first;
    float x = kTabLeft;
    for (size_t i = first; i < count; ++i) {
        if (x + widths[i] > kTabLeft + room && i != first) {
            break;
        }
        layout.tabs.push_back({i, x, widths[i]});
        x += widths[i] + kTabGap;
    }
    layout.new_tab_x = x;
    return layout;
}

}  // namespace vellum::ui
