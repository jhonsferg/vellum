// SPDX-License-Identifier: MIT
#include "ui/outline_panel.h"

#include <algorithm>
#include <utility>

#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"
#include "render/fonts.h"
#include "render/theme.h"
#include "ui/style.h"

namespace vellum::ui {

namespace {
constexpr float kRow = 26.0F;
constexpr float kPad = 8.0F;
constexpr float kIndent = 12.0F;
}  // namespace

namespace {

// Stroked 14 × 14 icons centred on the origin.
void draw_icon(SkCanvas* canvas, OutlinePanel::Icon icon, SkColor color) {
    const SkPaint pen = stroke(color, 1.3F);
    const auto line = [&](float x0, float y0, float x1, float y1) {
        canvas->drawLine(x0, y0, x1, y1, pen);
    };
    switch (icon) {
        case OutlinePanel::Icon::Up:
            line(0, 6, 0, -5);
            line(-4, -1, 0, -5);
            line(4, -1, 0, -5);
            break;
        case OutlinePanel::Icon::Folder:
        case OutlinePanel::Icon::FolderOpen:
            // Flap and body; filled when open.
            line(-6, -3, -6, -5);
            line(-6, -5, -2, -5);
            line(-2, -5, 0, -3);
            canvas->drawRoundRect(SkRect::MakeLTRB(-6, -3, 6, 5), 1.5F, 1.5F, pen);
            if (icon == OutlinePanel::Icon::FolderOpen) {
                canvas->drawRoundRect(SkRect::MakeLTRB(-6, -3, 6, 5), 1.5F, 1.5F,
                                      fill(SkColorSetA(color, 70)));
            }
            break;
        case OutlinePanel::Icon::File:
            canvas->drawRoundRect(SkRect::MakeLTRB(-4.5F, -6, 4.5F, 6), 1.5F, 1.5F, pen);
            line(-2, -2, 2, -2);
            line(-2, 1, 2, 1);
            break;
        case OutlinePanel::Icon::None:
            break;
    }
}

SkRect section_rect(int index, float top) {
    const float width = (OutlinePanel::kWidth - 17.0F) / 2.0F;
    return SkRect::MakeXYWH(8.0F + (static_cast<float>(index) * width), top + 8.0F, width, 26.0F);
}

}  // namespace

std::optional<OutlinePanel::Section> OutlinePanel::section_at(float x, float y) const {
    for (int i = 0; i < 2; ++i) {
        if (section_rect(i, top_ - kHeader).contains(x, y)) {
            return i == 0 ? Section::Outline : Section::Files;
        }
    }
    return std::nullopt;
}

void OutlinePanel::set_entries(std::vector<Entry> entries, bool keep_position) {
    entries_ = std::move(entries);
    if (!keep_position) {
        offset_ = 0.0F;
    }
    current_ = static_cast<size_t>(-1);
    hover_ = -1;
}

void OutlinePanel::scroll(float delta) {
    const float total = (kRow * static_cast<float>(entries_.size())) + (2.0F * kPad);
    offset_ = std::clamp(offset_ + delta, 0.0F, std::max(0.0F, total - height_));
}

int OutlinePanel::hit(float x, float y) const {
    if (x < 0.0F || x >= kWidth || y < top_ || y >= top_ + height_) {
        return -1;
    }
    const float local = y - top_ - kPad + offset_;
    const auto row = static_cast<size_t>(local / kRow);
    return local >= 0.0F && row < entries_.size() ? static_cast<int>(row) : -1;
}

bool OutlinePanel::hover(float x, float y) {
    const int under = hit(x, y);
    const bool changed = under != hover_;
    hover_ = under;
    return changed;
}

void OutlinePanel::draw(SkCanvas* canvas, const render::Theme& theme, float top, float height,
                        size_t current) {
    // Header with the two views; the list goes below.
    canvas->drawRect(SkRect::MakeXYWH(0.0F, top, kWidth, height), fill(theme.menubar_bg_color));
    const SkRect track = SkRect::MakeLTRB(6.0F, top + 6.0F, kWidth - 7.0F, top + 36.0F);
    highlight(canvas, track, theme.tab_bar_color, 8.0F);
    for (int i = 0; i < 2; ++i) {
        const bool on = (i == 0) == (section_ == Section::Outline);
        const SkRect box = section_rect(i, top);
        if (on) {
            highlight(canvas, box.makeInset(1.0F, 0.0F), theme.chrome_button_active_bg);
        }
        const SkFont tab_font = render::ui_font(12.0F, on);
        const std::string_view label = i == 0 ? tr("Índice") : tr("Archivos");
        text(canvas, label, box.centerX() - (text_width(tab_font, label) / 2.0F),
             centered_baseline(tab_font, box.centerY()), tab_font,
             on ? theme.heading_color : theme.muted_text_color);
    }
    canvas->drawRect(SkRect::MakeXYWH(kWidth - 1.0F, top, 1.0F, height),
                     fill(theme.chrome_border_color));
    top += kHeader;
    height -= kHeader;
    top_ = top;
    height_ = height;
    if (current != current_ && current < entries_.size()) {
        // On a section change, make it visible without repositioning on every wheel step.
        const float row = kPad + (kRow * static_cast<float>(current));
        if (row < offset_ || row + kRow > offset_ + height) {
            offset_ = std::max(0.0F, row - (height / 2.0F));
        }
    }
    current_ = current;
    scroll(0.0F);

    SkPaint paint;
    paint.setAntiAlias(true);
    canvas->save();
    canvas->clipRect(SkRect::MakeXYWH(0.0F, top, kWidth, height));
    paint.setColor(theme.menubar_bg_color);
    canvas->drawRect(SkRect::MakeXYWH(0.0F, top, kWidth, height), paint);
    paint.setColor(theme.chrome_border_color);
    canvas->drawRect(SkRect::MakeXYWH(kWidth - 1.0F, top, 1.0F, height), paint);

    const SkFont font = render::ui_font(12.5F);
    if (entries_.empty()) {
        paint.setColor(theme.syntax_comment_color);
        const std::string_view none =
            section_ == Section::Outline ? tr("Sin encabezados") : tr("Sin documentos");
        canvas->drawSimpleText(none.data(), none.size(), SkTextEncoding::kUTF8, 16.0F,
                               top + kPad + 17.0F, font, paint);
    }
    const auto first = static_cast<size_t>(std::max(0.0F, offset_ - kPad) / kRow);
    for (size_t i = first; i < entries_.size(); ++i) {
        const float y = top + kPad + (kRow * static_cast<float>(i)) - offset_;
        if (y > top + height) {
            break;
        }
        const Entry& entry = entries_[i];
        const bool here = i == current;
        if (here || std::cmp_equal(i, hover_)) {
            paint.setColor(theme.chrome_button_active_bg);
            canvas->drawRoundRect(SkRect::MakeXYWH(6.0F, y, kWidth - 13.0F, kRow - 2.0F), 5.0F,
                                  5.0F, paint);
        }
        if (here) {
            paint.setColor(theme.chrome_accent_color);
            canvas->drawRoundRect(SkRect::MakeXYWH(6.0F, y + 4.0F, 3.0F, kRow - 10.0F), 1.5F, 1.5F,
                                  paint);
        }
        float x = 16.0F + (kIndent * static_cast<float>(entry.level - 1));
        if (entry.icon != Icon::None) {
            canvas->save();
            canvas->translate(x + 6.0F, y + ((kRow - 2.0F) / 2.0F));
            draw_icon(canvas, entry.icon,
                      here ? theme.chrome_accent_color : theme.muted_text_color);
            canvas->restore();
            x += 20.0F;
        }
        paint.setColor(here || entry.level == 1 ? theme.text_color : theme.quote_color);
        canvas->save();
        canvas->clipRect(SkRect::MakeLTRB(x, y, kWidth - 12.0F, y + kRow));
        canvas->drawSimpleText(entry.title.data(), entry.title.size(), SkTextEncoding::kUTF8, x,
                               y + 16.5F, font, paint);
        canvas->restore();
    }
    canvas->restore();
}

}  // namespace vellum::ui
