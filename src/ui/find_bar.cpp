// SPDX-License-Identifier: MIT
#include "ui/find_bar.h"

#include <algorithm>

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

constexpr float kWidth = 420.0F;
constexpr float kRow = 36.0F;
constexpr float kFieldWidth = 220.0F;

// Rectangles relative to the corner of the bar.
SkRect field(int row) {
    return SkRect::MakeXYWH(8.0F, 7.0F + (kRow * static_cast<float>(row)), kFieldWidth, 26.0F);
}
SkRect previous_button() { return SkRect::MakeXYWH(314.0F, 8.0F, 30.0F, 24.0F); }
SkRect next_button() { return SkRect::MakeXYWH(346.0F, 8.0F, 30.0F, 24.0F); }
SkRect close_button() { return SkRect::MakeXYWH(382.0F, 8.0F, 30.0F, 24.0F); }
SkRect one_button() { return SkRect::MakeXYWH(236.0F, 44.0F, 96.0F, 24.0F); }
SkRect all_button() { return SkRect::MakeXYWH(338.0F, 44.0F, 74.0F, 24.0F); }

SkPaint paint_of(SkColor color) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(color);
    return paint;
}

void text_at(SkCanvas* canvas, std::string_view text, float x, float y, const SkFont& font,
             SkColor color) {
    canvas->drawSimpleText(text.data(), text.size(), SkTextEncoding::kUTF8, x, y, font,
                           paint_of(color));
}

}  // namespace

void FindBar::open(bool replace) {
    visible_ = true;
    replace_ = replace;
    focus(Part::Query);
}

void FindBar::focus(Part part) {
    focus_ = part == Part::Replacement && replace_ ? Part::Replacement : Part::Query;
    fresh_ = true;
}

void FindBar::switch_field() { focus(focus_ == Part::Query ? Part::Replacement : Part::Query); }

bool FindBar::type(std::string_view text) {
    std::string& target = focus_ == Part::Replacement ? replacement_ : query_;
    if (fresh_) {
        target.clear();
        fresh_ = false;
    }
    // A single line of reasonable size.
    for (const char c : text) {
        if (c != '\n' && c != '\r' && target.size() < 200) {
            target += c;
        }
    }
    return focus_ == Part::Query;
}

bool FindBar::backspace() {
    std::string& target = focus_ == Part::Replacement ? replacement_ : query_;
    if (fresh_) {
        target.clear();
        fresh_ = false;
    } else {
        while (!target.empty() && (static_cast<unsigned char>(target.back()) & 0xC0U) == 0x80U) {
            target.pop_back();
        }
        if (!target.empty()) {
            target.pop_back();
        }
    }
    return focus_ == Part::Query;
}

void FindBar::draw(SkCanvas* canvas, const render::Theme& theme, float right, float top,
                   size_t current, size_t count) {
    spot_.reset();
    if (!visible_) {
        return;
    }
    left_ = std::max(right - kWidth - 16.0F, 0.0F);
    top_ = top + 8.0F;
    const float height = replace_ ? (2.0F * kRow) + 6.0F : kRow + 4.0F;

    canvas->save();
    canvas->translate(left_, top_);
    const SkRect frame = SkRect::MakeWH(kWidth, height);
    panel(canvas, frame, theme);

    const SkFont font = render::ui_font(12.5F);
    for (int row = 0; row < (replace_ ? 2 : 1); ++row) {
        const Part part = row == 0 ? Part::Query : Part::Replacement;
        const std::string& value = row == 0 ? query_ : replacement_;
        const SkRect box = field(row);
        canvas->drawRoundRect(box, 5.0F, 5.0F, paint_of(theme.background_color));
        SkPaint border =
            paint_of(focus_ == part ? theme.chrome_accent_color : theme.chrome_border_color);
        border.setStyle(SkPaint::kStroke_Style);
        canvas->drawRoundRect(box, 5.0F, 5.0F, border);

        canvas->save();
        canvas->clipRect(box.makeInset(6.0F, 1.0F));
        const float width = font.measureText(value.data(), value.size(), SkTextEncoding::kUTF8);
        // If it does not fit, show the end, which is where typing happens.
        const float x = box.left() + 8.0F - std::max(width - box.width() + 18.0F, 0.0F);
        if (value.empty()) {
            text_at(canvas, row == 0 ? tr("Buscar") : tr("Reemplazar con"), x, box.top() + 17.0F,
                    font, theme.syntax_comment_color);
        } else {
            text_at(canvas, value, x, box.top() + 17.0F, font, theme.text_color);
        }
        if (focus_ == part) {
            canvas->drawRect(SkRect::MakeXYWH(x + width + 1.0F, box.top() + 5.0F, 1.5F, 16.0F),
                             paint_of(theme.chrome_accent_color));
            spot_ = TextSpot{box.makeOffset(left_, top_), x + width + 1.0F - box.left()};
        }
        canvas->restore();
    }

    const std::string counter =
        query_.empty() ? std::string()
        : count == 0   ? std::string(tr("Sin resultados"))
                       : std::to_string(current + 1) + " " + tr("de") + " " + std::to_string(count);
    text_at(canvas, counter, 236.0F, 24.0F, render::ui_font(11.0F), theme.quote_color);

    auto button = [&](const SkRect& box, std::string_view label) {
        canvas->drawRoundRect(box, 5.0F, 5.0F, paint_of(theme.chrome_button_active_bg));
        const float width = font.measureText(label.data(), label.size(), SkTextEncoding::kUTF8);
        text_at(canvas, label, box.centerX() - (width / 2.0F), box.centerY() + 4.5F, font,
                theme.text_color);
    };
    button(previous_button(), "");
    button(next_button(), "");
    button(close_button(), "");
    // Stroked icons: the interface font has no arrows.
    SkPaint pen = paint_of(theme.text_color);
    pen.setStyle(SkPaint::kStroke_Style);
    pen.setStrokeWidth(1.6F);
    auto chevron = [&](const SkRect& box, float way) {
        const float x = box.centerX();
        const float y = box.centerY();
        canvas->drawLine(x - 4.5F, y - (2.5F * way), x, y + (2.5F * way), pen);
        canvas->drawLine(x, y + (2.5F * way), x + 4.5F, y - (2.5F * way), pen);
    };
    chevron(previous_button(), -1.0F);
    chevron(next_button(), 1.0F);
    const float cx = close_button().centerX();
    const float cy = close_button().centerY();
    canvas->drawLine(cx - 4.0F, cy - 4.0F, cx + 4.0F, cy + 4.0F, pen);
    canvas->drawLine(cx - 4.0F, cy + 4.0F, cx + 4.0F, cy - 4.0F, pen);
    if (replace_) {
        button(one_button(), tr("Reemplazar"));
        button(all_button(), tr("Todo"));
    }
    canvas->restore();
}

FindBar::Part FindBar::hit(float x, float y) const {
    if (!visible_) {
        return Part::Outside;
    }
    const float local_x = x - left_;
    const float local_y = y - top_;
    const float height = replace_ ? (2.0F * kRow) + 6.0F : kRow + 4.0F;
    if (local_x < 0.0F || local_x >= kWidth || local_y < 0.0F || local_y >= height) {
        return Part::Outside;
    }
    const auto in = [&](const SkRect& box) { return box.contains(local_x, local_y); };
    if (in(field(0))) {
        return Part::Query;
    }
    if (replace_ && in(field(1))) {
        return Part::Replacement;
    }
    if (in(previous_button())) {
        return Part::Previous;
    }
    if (in(next_button())) {
        return Part::Next;
    }
    if (in(close_button())) {
        return Part::Close;
    }
    if (replace_ && in(one_button())) {
        return Part::One;
    }
    if (replace_ && in(all_button())) {
        return Part::All;
    }
    return Part::Panel;
}

}  // namespace vellum::ui
