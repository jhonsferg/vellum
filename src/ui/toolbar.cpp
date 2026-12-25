// SPDX-License-Identifier: MIT
#include "ui/toolbar.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>

#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "render/fonts.h"
#include "render/theme.h"
#include "ui/chrome.h"

namespace vellum::ui {

namespace {

using Tool = Toolbar::Tool;

constexpr float kButton = 32.0F;
constexpr float kGap = 2.0F;
constexpr float kZoomValue = 56.0F;
constexpr float kEdge = 8.0F;
// Room for the View/Editor switch, on the right.
constexpr float kSwitchRoom = 212.0F;
constexpr auto kTooltipDelay = std::chrono::milliseconds(450);

constexpr std::array<Tool, 10> kTools = {
    Tool::Outline, Tool::Open,      Tool::Print,  Tool::Export, Tool::Search,
    Tool::ZoomOut, Tool::ZoomReset, Tool::ZoomIn, Tool::Theme,  Tool::FullScreen};

SkRect button_at(float x, float width = kButton) {
    return SkRect::MakeXYWH(x, kMenubarHeight + ((kToolbarHeight - kButton) / 2.0F), width,
                            kButton);
}

SkRect rect_of(Tool tool, float width) {
    const float step = kButton + kGap;
    const float centre = std::max(width / 2.0F, kEdge + (5.0F * step) + 70.0F);
    switch (tool) {
        case Tool::Outline:
            return button_at(kEdge);
        case Tool::Open:
            return button_at(kEdge + step + 9.0F);
        case Tool::Print:
            return button_at(kEdge + (2.0F * step) + 9.0F);
        case Tool::Export:
            return button_at(kEdge + (3.0F * step) + 9.0F);
        case Tool::Search:
            return button_at(kEdge + (4.0F * step) + 18.0F);
        case Tool::ZoomOut:
            return button_at(centre - (kZoomValue / 2.0F) - step);
        case Tool::ZoomReset:
            return button_at(centre - (kZoomValue / 2.0F), kZoomValue);
        case Tool::ZoomIn:
            return button_at(centre + (kZoomValue / 2.0F) + kGap);
        case Tool::Theme:
            return button_at(width - kSwitchRoom - (2.0F * step) - 10.0F);
        case Tool::FullScreen:
            return button_at(width - kSwitchRoom - step - 10.0F);
    }
    return SkRect::MakeEmpty();
}

std::string_view label_of(Tool tool) {
    switch (tool) {
        case Tool::Outline:
            return tr("Panel lateral   Ctrl+Shift+O");
        case Tool::Open:
            return tr("Abrir   Ctrl+O");
        case Tool::Print:
            return tr("Imprimir   Ctrl+P");
        case Tool::Export:
            return tr("Exportar a PDF   Ctrl+Shift+E");
        case Tool::Search:
            return tr("Buscar   Ctrl+F");
        case Tool::ZoomOut:
            return tr("Alejar   Ctrl+-");
        case Tool::ZoomReset:
            return tr("Tamaño normal   Ctrl+0");
        case Tool::ZoomIn:
            return tr("Acercar   Ctrl++");
        case Tool::Theme:
            return tr("Cambiar tema");
        case Tool::FullScreen:
            return tr("Modo lectura   F11");
    }
    return {};
}

// Stroked icons in an 18 × 18 box centred on the origin.
void icon(SkCanvas* canvas, Tool tool, const SkPaint& pen) {
    const auto line = [&](float x0, float y0, float x1, float y1) {
        canvas->drawLine(x0, y0, x1, y1, pen);
    };
    const auto shape = [&](std::initializer_list<SkPoint> points, bool closed) {
        SkPathBuilder path;
        bool first = true;
        for (const SkPoint& point : points) {
            first ? path.moveTo(point) : path.lineTo(point);
            first = false;
        }
        if (closed) {
            path.close();
        }
        canvas->drawPath(path.detach(), pen);
    };
    switch (tool) {
        case Tool::Outline:
            canvas->drawRoundRect(SkRect::MakeLTRB(-8, -7, 8, 7), 2, 2, pen);
            line(-2.5F, -7, -2.5F, 7);
            line(-6, -3, -4.5F, -3);
            line(-6, 0, -4.5F, 0);
            break;
        case Tool::Open:
            shape({{-8, 6}, {-8, -6}, {-3, -6}, {-1, -3.5F}, {8, -3.5F}, {8, 6}}, true);
            break;
        case Tool::Print:
            shape({{-4.5F, -3}, {-4.5F, -8}, {4.5F, -8}, {4.5F, -3}}, false);
            shape({{-4.5F, 4}, {-8, 4}, {-8, -3}, {8, -3}, {8, 4}, {4.5F, 4}}, false);
            shape({{-4.5F, 1}, {4.5F, 1}, {4.5F, 8}, {-4.5F, 8}}, true);
            break;
        case Tool::Export:
            line(0, -8, 0, 3);
            shape({{-4, -1}, {0, 3}, {4, -1}}, false);
            shape({{-7.5F, 3}, {-7.5F, 7.5F}, {7.5F, 7.5F}, {7.5F, 3}}, false);
            break;
        case Tool::Search:
            canvas->drawCircle(-1.5F, -1.5F, 5.5F, pen);
            line(2.6F, 2.6F, 7.5F, 7.5F);
            break;
        case Tool::ZoomOut:
            line(-5.5F, 0, 5.5F, 0);
            break;
        case Tool::ZoomIn:
            line(-5.5F, 0, 5.5F, 0);
            line(0, -5.5F, 0, 5.5F);
            break;
        case Tool::Theme: {
            // Half disc: light and dark.
            canvas->drawCircle(0, 0, 7.0F, pen);
            SkPaint half = pen;
            half.setStyle(SkPaint::kFill_Style);
            canvas->drawArc(SkRect::MakeLTRB(-7, -7, 7, 7), -90, 180, true, half);
            break;
        }
        case Tool::FullScreen:
            shape({{-7.5F, -3}, {-7.5F, -7.5F}, {-3, -7.5F}}, false);
            shape({{3, -7.5F}, {7.5F, -7.5F}, {7.5F, -3}}, false);
            shape({{7.5F, 3}, {7.5F, 7.5F}, {3, 7.5F}}, false);
            shape({{-3, 7.5F}, {-7.5F, 7.5F}, {-7.5F, 3}}, false);
            break;
        case Tool::ZoomReset:
            break;
    }
}

}  // namespace

void Toolbar::draw(SkCanvas* canvas, float width, const render::Theme& theme,
                   const State& state) const {
    canvas->drawRect(SkRect::MakeXYWH(0.0F, kMenubarHeight, width, kToolbarHeight),
                     fill(theme.menubar_bg_color));
    canvas->drawRect(SkRect::MakeXYWH(0.0F, kMenubarHeight + kToolbarHeight - 1.0F, width, 1.0F),
                     fill(theme.chrome_border_color));
    const SkFont font = render::ui_font(12.0F);
    for (const Tool tool : kTools) {
        const SkRect box = rect_of(tool, width);
        const bool hovered = hover_ == tool;
        const bool on = tool == Tool::Outline && state.outline;
        if (hovered || on) {
            highlight(canvas, box, on ? theme.chrome_button_active_bg : theme.hover_color);
        }
        const SkColor color = hovered || on ? theme.heading_color : theme.chrome_text_color;
        if (tool == Tool::ZoomReset) {
            const std::string value = std::to_string(state.zoom_percent) + " %";
            text(canvas, value, box.centerX() - (text_width(font, value) / 2.0F),
                 centered_baseline(font, box.centerY()), font, color);
            continue;
        }
        canvas->save();
        canvas->translate(box.centerX(), box.centerY());
        icon(canvas, tool, stroke(color, 1.5F));
        canvas->restore();
    }
    // Separators between groups.
    for (const Tool after : {Tool::Outline, Tool::Export}) {
        const SkRect box = rect_of(after, width);
        canvas->drawRect(SkRect::MakeXYWH(box.right() + 5.0F, box.top() + 7.0F, 1.0F, 18.0F),
                         fill(theme.chrome_border_color));
    }
}

void Toolbar::draw_tooltip(SkCanvas* canvas, float width, const render::Theme& theme) const {
    if (!hover_ || std::chrono::steady_clock::now() - since_ < kTooltipDelay) {
        return;
    }
    const SkFont font = render::ui_font(11.5F);
    const std::string_view label = label_of(*hover_);
    const float wide = text_width(font, label) + 20.0F;
    const SkRect anchor = rect_of(*hover_, width);
    const float x =
        std::clamp(anchor.centerX() - (wide / 2.0F), 6.0F, std::max(width - wide - 6.0F, 6.0F));
    const SkRect box = SkRect::MakeXYWH(x, anchor.bottom() + 8.0F, wide, 28.0F);
    panel(canvas, box, theme, 7.0F);
    text(canvas, label, box.left() + 10.0F, centered_baseline(font, box.centerY()), font,
         theme.text_color);
}

std::optional<Toolbar::Tool> Toolbar::hit(float x, float y, float width) {
    for (const Tool tool : kTools) {
        if (rect_of(tool, width).contains(x, y)) {
            return tool;
        }
    }
    return std::nullopt;
}

bool Toolbar::hover(float x, float y, float width) {
    const std::optional<Tool> under = hit(x, y, width);
    if (under == hover_) {
        return false;
    }
    hover_ = under;
    since_ = std::chrono::steady_clock::now();
    return true;
}

bool Toolbar::animating() const {
    return hover_ && std::chrono::steady_clock::now() - since_ <
                         kTooltipDelay + std::chrono::milliseconds(50);
}

}  // namespace vellum::ui
