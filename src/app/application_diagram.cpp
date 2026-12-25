// SPDX-License-Identifier: MIT
// Enlarged view of a diagram: wheel to zoom, drag to move.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "app/application.h"
#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "render/fonts.h"

namespace vellum::app {

namespace {
constexpr float kMinScale = 0.1F;
constexpr float kMaxScale = 8.0F;
}  // namespace

// (x, y) in document coordinates. true if there was a diagram there.
bool Application::open_diagram(float x, float y) {
    for (const auto& block : active_tab().paragraph_builder.blocks()) {
        const float left = theme_.margin_x + block.indent_x;
        if (block.diagram && y >= block.top && y < block.top + block.height && x >= left &&
            x < left + block.width) {
            diagram_view_ = DiagramView{block.diagram, block.diagram_width, block.diagram_height,
                                        active_tab().id, active_tab().revision};
            fit_diagram();
            selection_ = {};
            selecting_ = false;
            needs_redraw_ = true;
            return true;
        }
    }
    return false;
}

// Whole and centred; never enlarged more than twice.
void Application::fit_diagram() {
    const auto vp = compute_viewport();
    DiagramView& view = *diagram_view_;
    view.scale =
        std::clamp(std::min((vp.width - 80.0F) / view.width, (vp.height - 80.0F) / view.height),
                   kMinScale, 2.0F);
    view.x = (vp.width - (view.width * view.scale)) / 2.0F;
    view.y = (vp.height - (view.height * view.scale)) / 2.0F;
}

// Zooms keeping the point (x, y) of the view still.
void Application::zoom_diagram(float factor, float x, float y) {
    DiagramView& view = *diagram_view_;
    const float scale = std::clamp(view.scale * factor, kMinScale, kMaxScale);
    view.x = x - ((x - view.x) * scale / view.scale);
    view.y = y - ((y - view.y) * scale / view.scale);
    view.scale = scale;
    needs_redraw_ = true;
}

// true if the event stays in the enlarged view.
bool Application::diagram_event(const platform::InputEvent& event) {
    using platform::InputEventType;
    if (!diagram_view_) {
        return false;
    }
    const auto vp = compute_viewport();
    const bool inside = event.mouse_y >= vp.y && event.mouse_y < vp.y + vp.height;
    switch (event.type) {
        case InputEventType::MouseWheel:
            zoom_diagram(std::pow(1.2F, event.scroll_y), mouse_x_ - vp.x, mouse_y_ - vp.y);
            return true;
        case InputEventType::MouseButtonDown:
            if (!inside) {
                diagram_view_.reset();  // menus and tabs keep working
                needs_redraw_ = true;
                return false;
            }
            if (event.clicks > 1 ||
                (event.mouse_button == 1 && event.mouse_x > vp.x + vp.width - 48 &&
                 event.mouse_y < vp.y + 48)) {
                diagram_view_.reset();
            } else if (event.mouse_button == 1) {
                diagram_view_->dragging = true;
                diagram_view_->grab_x = event.mouse_x - diagram_view_->x;
                diagram_view_->grab_y = event.mouse_y - diagram_view_->y;
            }
            needs_redraw_ = true;
            return true;
        case InputEventType::MouseButtonUp:
            diagram_view_->dragging = false;
            return true;
        case InputEventType::MouseMove:
            mouse_x_ = event.mouse_x;
            mouse_y_ = event.mouse_y;
            if (diagram_view_->dragging) {
                diagram_view_->x = event.mouse_x - diagram_view_->grab_x;
                diagram_view_->y = event.mouse_y - diagram_view_->grab_y;
                needs_redraw_ = true;
                return true;
            }
            return false;  // so that menus keep highlighting
        case InputEventType::KeyDown: {
            if (event.ctrl || event.alt) {
                return false;
            }
            const auto key = static_cast<SDL_Keycode>(event.key_code);
            if (key == SDLK_ESCAPE) {
                diagram_view_.reset();
            } else if (key == SDLK_PLUS || key == SDLK_KP_PLUS || key == SDLK_EQUALS) {
                zoom_diagram(1.2F, vp.width / 2.0F, vp.height / 2.0F);
            } else if (key == SDLK_MINUS || key == SDLK_KP_MINUS) {
                zoom_diagram(1.0F / 1.2F, vp.width / 2.0F, vp.height / 2.0F);
            } else if (key == SDLK_0 || key == SDLK_KP_0) {
                fit_diagram();
            }
            needs_redraw_ = true;
            return true;
        }
        default:
            return false;
    }
}

void Application::draw_diagram(SkCanvas* canvas) {
    // Another tab, text or mode: what was shown is no longer valid.
    if (diagram_view_ && (tabs_.empty() || diagram_view_->tab != active_tab().id ||
                          diagram_view_->revision != active_tab().revision ||
                          chrome_.view_mode() != ui::ViewMode::Preview)) {
        diagram_view_.reset();
    }
    if (!diagram_view_) {
        return;
    }
    const auto vp = compute_viewport();
    const DiagramView& view = *diagram_view_;
    SkPaint paint;
    paint.setAntiAlias(true);
    canvas->save();
    canvas->clipRect(SkRect::MakeXYWH(vp.x, vp.y, vp.width, vp.height));
    paint.setColor(theme_.code_block_color);
    canvas->drawRect(SkRect::MakeXYWH(vp.x, vp.y, vp.width, vp.height), paint);
    canvas->save();
    canvas->translate(vp.x + view.x, vp.y + view.y);
    canvas->scale(view.scale, view.scale);
    canvas->drawPicture(view.picture);
    canvas->restore();

    const float cx = vp.x + vp.width - 26.0F;
    const float cy = vp.y + 26.0F;
    paint.setColor(theme_.chrome_button_active_bg);
    canvas->drawCircle(cx, cy, 16.0F, paint);
    paint.setColor(theme_.text_color);
    paint.setStrokeWidth(1.6F);
    canvas->drawLine(cx - 5.0F, cy - 5.0F, cx + 5.0F, cy + 5.0F, paint);
    canvas->drawLine(cx - 5.0F, cy + 5.0F, cx + 5.0F, cy - 5.0F, paint);

    char hint[96];
    std::snprintf(hint, sizeof(hint),
                  tr("%.0f %%  ·  rueda: zoom  ·  arrastrar: mover  ·  0: ajustar  ·  Esc"),
                  static_cast<double>(view.scale * 100.0F));
    paint.setColor(theme_.quote_color);
    const SkFont font = render::ui_font(11.5F);
    canvas->drawSimpleText(hint, std::strlen(hint), SkTextEncoding::kUTF8, vp.x + 16.0F,
                           vp.y + vp.height - 14.0F, font, paint);
    canvas->restore();
}

}  // namespace vellum::app
