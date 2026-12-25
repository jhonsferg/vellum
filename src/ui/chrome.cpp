// SPDX-License-Identifier: MIT
#include "ui/chrome.h"

#include <algorithm>
#include <string_view>

#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"
#include "include/core/SkRRect.h"
#include "render/fonts.h"
#include "render/theme.h"

namespace vellum::ui {

namespace {

// Inner geometry of a tab.
constexpr float kTabPadX = 14.0F;
constexpr float kTabTop = 5.0F;  // air above the tabs
constexpr float kTabCloseSize = 18.0F;
constexpr float kTabCloseRight = 7.0F;
constexpr std::string_view kDirtyMark = "* ";

// Mode switch.
constexpr float kSegment = 66.0F;
constexpr float kSwitchHeight = 24.0F;
constexpr float kSwitchRight = 8.0F;

SkRect segment_rect(float window_width, int index) {
    return SkRect::MakeXYWH(
        window_width - kSwitchRight - (static_cast<float>(3 - index) * kSegment),
        kMenubarHeight + ((kToolbarHeight - kSwitchHeight) / 2.0F), kSegment, kSwitchHeight);
}

// Cuts at whole characters and appends "…".
std::string elided(const SkFont& font, std::string_view value, float room) {
    std::string out(value);
    if (text_width(font, out) <= room) {
        return out;
    }
    while (!out.empty()) {
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) {
            out.pop_back();
        }
        if (!out.empty()) {
            out.pop_back();
        }
        if (text_width(font, out + "\xE2\x80\xA6") <= room) {
            break;
        }
    }
    return out + "\xE2\x80\xA6";
}

SkRect close_rect(const TabSpan& span) {
    const float top = kTabsTop + kTabTop + ((kTabBarHeight - kTabTop - kTabCloseSize) / 2.0F);
    return SkRect::MakeXYWH(span.x + span.width - kTabCloseSize - kTabCloseRight, top,
                            kTabCloseSize, kTabCloseSize);
}

SkRect new_tab_rect(float x) {
    return SkRect::MakeXYWH(x + 3.0F, kTabsTop + kTabTop + 4.0F, 23.0F, 23.0F);
}

}  // namespace

void Chrome::toggle_view_mode() {
    view_mode_ = (view_mode_ == ViewMode::Preview) ? ViewMode::Edit : ViewMode::Preview;
}

void Chrome::draw_mode_switch(SkCanvas* canvas, float width, const render::Theme& theme) const {
    const SkRect track = SkRect::MakeLTRB(
        segment_rect(width, 0).left() - 2.0F, segment_rect(width, 0).top() - 1.0F,
        segment_rect(width, 2).right() + 2.0F, segment_rect(width, 0).bottom() + 1.0F);
    highlight(canvas, track, theme.tab_bar_color, 8.0F);
    const int selected = view_mode_ == ViewMode::Preview ? 0 : split_ ? 1 : 2;
    for (int i = 0; i < 3; ++i) {
        const bool on = i == selected;
        const SkRect box = segment_rect(width, i);
        if (on) {
            highlight(canvas, box.makeInset(0.0F, 1.0F), theme.chrome_button_active_bg);
        }
        const SkFont font = render::ui_font(12.0F, on);
        const std::string_view label = i == 0   ? tr("Vista")
                                       : i == 1 ? tr("Dividida")
                                                : tr("Editor");
        text(canvas, label, box.centerX() - (text_width(font, label) / 2.0F),
             centered_baseline(font, box.centerY()), font,
             on ? theme.heading_color : theme.muted_text_color);
    }
}

std::optional<Chrome::Segment> Chrome::hit_test_mode(float x, float y, float width) {
    for (int i = 0; i < 3; ++i) {
        if (segment_rect(width, i).contains(x, y)) {
            return static_cast<Segment>(i);
        }
    }
    return std::nullopt;
}

void Chrome::draw_tab_bar(SkCanvas* canvas, float window_width, const render::Theme& theme,
                          const std::vector<std::string>& tab_names, size_t active_tab) {
    const float bar_y = kTabsTop;
    const float bottom = bar_y + kTabBarHeight;
    canvas->drawRect(SkRect::MakeXYWH(0, bar_y, window_width, kTabBarHeight),
                     fill(theme.tab_bar_color));
    canvas->drawRect(SkRect::MakeLTRB(0, bottom - 1.0F, window_width, bottom),
                     fill(theme.chrome_border_color));

    const SkFont font = render::ui_font(13.0F);
    std::vector<float> widths;
    widths.reserve(tab_names.size());
    for (const std::string& name : tab_names) {
        widths.push_back(text_width(font, name) + (2.0F * kTabPadX) + kTabCloseSize);
    }
    tabs_ = layout_tabs(std::move(widths), window_width, active_tab, tabs_.first);

    for (const TabSpan& span : tabs_.tabs) {
        const bool active = span.index == active_tab;
        const bool hovered = hover_tab_.index == span.index;
        const SkRect body = SkRect::MakeLTRB(span.x, bar_y + kTabTop, span.x + span.width, bottom);
        // Rounded corners at the top only.
        const SkVector radii[4] = {{8.0F, 8.0F}, {8.0F, 8.0F}, {0.0F, 0.0F}, {0.0F, 0.0F}};
        SkRRect shape;
        shape.setRectRadii(body, radii);
        if (active) {
            // Same colour as the content and no line below: it blends into it.
            canvas->drawRRect(shape, fill(theme.background_color));
            canvas->save();
            canvas->clipRRect(shape, true);
            canvas->drawRect(SkRect::MakeXYWH(body.left(), body.top(), body.width(), 2.0F),
                             fill(theme.chrome_accent_color));
            canvas->restore();
        } else if (hovered) {
            canvas->drawRRect(shape, fill(theme.hover_color));
        }

        std::string_view name = tab_names[span.index];
        const bool dirty = name.starts_with(kDirtyMark);
        if (dirty) {
            name.remove_prefix(kDirtyMark.size());
        }
        const std::string label =
            elided(font, name, span.width - (2.0F * kTabPadX) - kTabCloseSize + 4.0F);
        text(canvas, label, span.x + kTabPadX, centered_baseline(font, body.centerY()), font,
             active ? theme.heading_color : theme.muted_text_color);

        // On the right: a dot if there are changes; "×" on hover or on the active tab.
        const SkRect close = close_rect(span);
        const bool over_close = hovered && hover_tab_.part == TabHit::Part::Close;
        if (over_close) {
            canvas->drawRoundRect(close, 5.0F, 5.0F, fill(theme.chrome_button_active_bg));
        }
        if (dirty && !over_close) {
            canvas->drawCircle(close.centerX(), close.centerY(), 4.0F,
                               fill(theme.chrome_accent_color));
        } else if (active || hovered) {
            SkPaint cross = fill(over_close ? theme.heading_color : theme.quote_color);
            cross.setStrokeWidth(1.4F);
            cross.setStrokeCap(SkPaint::kRound_Cap);
            const float x = close.centerX();
            const float y = close.centerY();
            canvas->drawLine(x - 3.5F, y - 3.5F, x + 3.5F, y + 3.5F, cross);
            canvas->drawLine(x - 3.5F, y + 3.5F, x + 3.5F, y - 3.5F, cross);
        }

        // Separator between inactive tabs.
        if (!active && !hovered && span.index + 1 != active_tab) {
            canvas->drawRect(SkRect::MakeXYWH(body.right() + 0.5F, body.top() + 7.0F, 1.0F,
                                              body.height() - 14.0F),
                             fill(theme.chrome_border_color));
        }
    }

    const SkRect plus = new_tab_rect(tabs_.new_tab_x);
    const bool over_plus = hover_tab_.part == TabHit::Part::NewTab;
    if (over_plus) {
        canvas->drawRoundRect(plus, 6.0F, 6.0F, fill(theme.chrome_button_active_bg));
    }
    SkPaint pen = fill(over_plus ? theme.heading_color : theme.quote_color);
    pen.setStrokeWidth(1.5F);
    pen.setStrokeCap(SkPaint::kRound_Cap);
    canvas->drawLine(plus.centerX() - 5.0F, plus.centerY(), plus.centerX() + 5.0F, plus.centerY(),
                     pen);
    canvas->drawLine(plus.centerX(), plus.centerY() - 5.0F, plus.centerX(), plus.centerY() + 5.0F,
                     pen);
}

void Chrome::draw_statusbar(SkCanvas* canvas, float width, float height, const render::Theme& theme,
                            const std::string& left, const std::string& right) {
    const float top = height - kStatusbarHeight;
    canvas->drawRect(SkRect::MakeXYWH(0.0F, top, width, kStatusbarHeight),
                     fill(theme.statusbar_bg_color));
    canvas->drawRect(SkRect::MakeXYWH(0.0F, top, width, 1.0F), fill(theme.chrome_border_color));

    const SkFont font = render::ui_font(11.5F);
    const float baseline = centered_baseline(font, top + (kStatusbarHeight / 2.0F));
    const float right_edge = width - 14.0F - text_width(font, right);
    text(canvas, right, right_edge, baseline, font, theme.muted_text_color);
    text(canvas, elided(font, left, std::max(right_edge - 38.0F, 0.0F)), 14.0F, baseline, font,
         theme.chrome_text_color);
}

void Chrome::draw_toast(SkCanvas* canvas, float width, float height, const render::Theme& theme,
                        const std::string& message, const Fade& fade) {
    const SkFont font = render::ui_font(12.5F);
    const std::string shown = elided(font, message, std::max(width - 80.0F, 0.0F));
    const float box_width = text_width(font, shown) + 32.0F;
    const SkRect box = SkRect::MakeXYWH((width - box_width) / 2.0F,
                                        height - kStatusbarHeight - 50.0F, box_width, 36.0F);
    begin_fade(canvas, box, fade);
    panel(canvas, box, theme, 18.0F);
    text(canvas, shown, box.left() + 16.0F, centered_baseline(font, box.centerY()), font,
         theme.text_color);
    canvas->restore();
}

// --- Hit testing ---

Chrome::TabHit Chrome::hit_test_tabs(float x, float y) const {
    if (y < kTabsTop + kTabTop || y >= kTabsTop + kTabBarHeight) {
        return {};
    }
    for (const TabSpan& span : tabs_.tabs) {
        if (x >= span.x && x < span.x + span.width) {
            return {close_rect(span).contains(x, y) ? TabHit::Part::Close : TabHit::Part::Tab,
                    span.index};
        }
    }
    if (new_tab_rect(tabs_.new_tab_x).contains(x, y)) {
        return {TabHit::Part::NewTab, SIZE_MAX};
    }
    return {};
}

}  // namespace vellum::ui
