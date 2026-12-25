// SPDX-License-Identifier: MIT
#include "ui/context_menu.h"

#include <algorithm>

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkRect.h"
#include "render/fonts.h"
#include "render/theme.h"

namespace vellum::ui {

namespace {
constexpr float kRow = 28.0F;
constexpr float kSeparator = 9.0F;
constexpr float kPad = 6.0F;
constexpr float kTextX = 16.0F;
constexpr float kShortcutGap = 36.0F;
}  // namespace

void ContextMenu::open(float x, float y, std::vector<Item> items, float window_width,
                       float window_height) {
    items_ = std::move(items);
    hover_ = -1;
    fade_.start();
    const SkFont font = render::ui_font(13.0F);
    const SkFont small = render::ui_font(11.5F);
    width_ = 200.0F;
    for (const Item& item : items_) {
        float row = text_width(font, item.label) + (2.0F * kTextX);
        if (!item.shortcut.empty()) {
            row += kShortcutGap + text_width(small, item.shortcut);
        }
        width_ = std::max(width_, row);
    }
    x_ = std::max(std::min(x, window_width - width_ - 4.0F), 0.0F);
    y_ = std::max(std::min(y, window_height - height() - 4.0F), 0.0F);
}

float ContextMenu::height() const {
    float total = 2.0F * kPad;
    for (const Item& item : items_) {
        total += item.separator ? kSeparator : kRow;
    }
    return total;
}

int ContextMenu::hit(float x, float y) const {
    if (x < x_ || x >= x_ + width_) {
        return -1;
    }
    float top = y_ + kPad;
    for (const Item& item : items_) {
        const float tall = item.separator ? kSeparator : kRow;
        if (y >= top && y < top + tall) {
            return !item.separator && item.enabled ? item.id : -1;
        }
        top += tall;
    }
    return -1;
}

bool ContextMenu::hover(float x, float y) {
    const int under = hit(x, y);
    const bool changed = under != hover_;
    hover_ = under;
    return changed;
}

void ContextMenu::draw(SkCanvas* canvas, const render::Theme& theme) const {
    if (items_.empty()) {
        return;
    }
    const SkRect box = SkRect::MakeXYWH(x_, y_, width_, height());
    begin_fade(canvas, box, fade_);
    panel(canvas, box, theme);
    const SkFont font = render::ui_font(13.0F);
    const SkFont small = render::ui_font(11.5F);
    float top = y_ + kPad;
    for (const Item& item : items_) {
        if (item.separator) {
            canvas->drawRect(SkRect::MakeXYWH(x_ + kTextX, top + (kSeparator / 2.0F),
                                              width_ - (2.0F * kTextX), 1.0F),
                             fill(theme.popup_border_color));
            top += kSeparator;
            continue;
        }
        const bool hovered = item.id == hover_;
        if (hovered) {
            highlight(canvas, SkRect::MakeXYWH(x_ + kPad, top, width_ - (2.0F * kPad), kRow),
                      theme.hover_color);
        }
        const float middle = top + (kRow / 2.0F);
        text(canvas, item.label, x_ + kTextX, centered_baseline(font, middle), font,
             !item.enabled ? theme.muted_text_color
             : hovered     ? theme.heading_color
                           : theme.text_color);
        if (!item.shortcut.empty()) {
            text(canvas, item.shortcut, x_ + width_ - kTextX - text_width(small, item.shortcut),
                 centered_baseline(small, middle), small, theme.muted_text_color);
        }
        top += kRow;
    }
    canvas->restore();
}

}  // namespace vellum::ui
