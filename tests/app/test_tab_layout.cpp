// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "ui/tab_layout.h"

using namespace vellum::ui;

TEST_CASE("Las pestañas que caben usan su ancho natural acotado", "[tabs]") {
    const TabLayout layout = layout_tabs({10.0F, 150.0F, 900.0F}, 1280.0F, 0, 0);
    REQUIRE(layout.tabs.size() == 3);
    CHECK(layout.tabs[0].width == kTabMinWidth);
    CHECK(layout.tabs[1].width == 150.0F);
    CHECK(layout.tabs[2].width == kTabMaxWidth);
    CHECK(layout.new_tab_x > layout.tabs[2].x + layout.tabs[2].width);
}

TEST_CASE("Con muchas pestañas la activa siempre se ve y nada se sale", "[tabs]") {
    const std::vector<float> widths(40, 180.0F);
    size_t first = 0;
    for (const size_t active : {0UL, 39UL, 20UL, 21UL, 0UL}) {
        const TabLayout layout = layout_tabs(widths, 800.0F, active, first);
        first = layout.first;
        bool visible = false;
        for (const TabSpan& span : layout.tabs) {
            visible = visible || span.index == active;
            CHECK(span.x + span.width <= 800.0F - kNewTabWidth);
        }
        CHECK(visible);
        CHECK(layout.new_tab_x + kNewTabWidth <= 800.0F);
    }
}

TEST_CASE("La tira no se mueve al elegir una pestaña ya visible", "[tabs]") {
    const std::vector<float> widths(20, 100.0F);
    const TabLayout end = layout_tabs(widths, 600.0F, 19, 0);
    const TabLayout same = layout_tabs(widths, 600.0F, end.tabs.front().index, end.first);
    CHECK(same.first == end.first);
    // Closing tabs leaves no gaps.
    CHECK(layout_tabs({100.0F, 100.0F}, 600.0F, 1, 17).first == 0);
    CHECK(layout_tabs({}, 600.0F, 0, 3).tabs.empty());
}
