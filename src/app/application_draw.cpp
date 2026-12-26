// SPDX-License-Identifier: MIT
// Drawing of one frame.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "app/application.h"
#include "editor/preprocess.h"
#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"
#include "render/fonts.h"
#include "render/scrolling.h"

namespace vellum::app {

// A document with nothing to show explains what can be done.
void Application::draw_empty_state(SkCanvas* canvas, const render::ContentViewport& vp) const {
    const SkFont title = render::ui_font(19.0F, true);
    const SkFont hint = render::ui_font(13.0F);
    const float centre = vp.x + (vp.width / 2.0F);
    const auto line = [&](const std::string_view value, const SkFont& font, float y,
                          SkColor color) {
        ui::text(canvas, value, centre - (ui::text_width(font, value) / 2.0F), y, font, color);
    };
    float y = vp.y + (vp.height * 0.42F);
    line(tr("Documento vacío"), title, y, theme_.heading_color);
    line(tr("Ctrl+E para escribir   ·   Ctrl+O para abrir un archivo"), hint, y + 30.0F,
         theme_.muted_text_color);
}

void Application::draw_frame(SkCanvas* canvas) {
    sync_menu();
    auto& tab = active_tab();
    const render::ContentViewport vp = compute_viewport();
    const auto width = view_width();
    const auto height = view_height();

    refresh_matches(false);
    refresh_outline();
    materialize_view();
    canvas->clear(theme_.background_color);
    canvas->save();
    canvas->scale(scale_, scale_);

    // Content (clipped to the viewport).
    canvas->save();
    canvas->clipRect(SkRect::MakeXYWH(vp.x, vp.y, vp.width, vp.height));
    canvas->translate(vp.x, vp.y);
    if (chrome_.view_mode() == ui::ViewMode::Preview) {
        document_renderer_.draw_preview(canvas, tab.paragraph_builder, theme_, tab.scroll_offset,
                                        vp.height, selection_,
                                        find_bar_.visible() ? &matches_ : nullptr, match_index_);
    } else {
        // Code and data files are edited as they are written.
        const std::string_view language = editor::code_language(tab.file_path);
        document_renderer_.set_live(live_editing_ && language.empty());
        document_renderer_.set_source_language(language);
        document_renderer_.set_base_dir(base_dir(tab));
        document_renderer_.draw_edit(
            canvas, theme_, content_width(), vp.height, tab.text_buffer.content(),
            tab.cursor.position, tab.cursor.selection_anchor, cursor_visible_, tab.scroll_offset,
            find_bar_.visible() ? &edit_matches_ : nullptr, match_index_);
    }
    canvas->restore();
    if (split_visible()) {
        if (preview_key_.first != tab.id) {
            update_preview();
        }
        draw_preview_pane(canvas);
    }

    if (outline_visible()) {
        outline_.draw(canvas, theme_, vp.y, vp.height, panel_current());
    }
    if (chrome_.view_mode() == ui::ViewMode::Preview && tab.paragraph_builder.blocks().empty()) {
        draw_empty_state(canvas, vp);
    }
    if (!reading_mode_) {
        custom_menu_.draw_menubar(canvas, width, theme_, chrome_.view_mode());
        toolbar_.draw(canvas, width, theme_,
                      {outline_open_, static_cast<int>(std::lround(zoom_ * 100.0F))});
        chrome_.draw_mode_switch(canvas, width, theme_);
        chrome_.draw_tab_bar(canvas, width, theme_, tab_display_names(), active_tab_index_);
    }

    // On the left, the target of the link under the mouse (or the zoom, if it is
    // not the normal one); on the right, the size of the document.
    std::string status = hover_url_.empty() ? tab_path_ : hover_url_;
    if (status.empty()) {
        status = tab.file_path;
    }
    const size_t words = tab.word_count();
    std::string info = std::to_string(words) + (words == 1 ? tr(" palabra") : tr(" palabras"));
    if (words > 0) {
        // 220 words per minute, reading silently.
        info += "   ·   " + std::to_string((words + 219) / 220) + tr(" min de lectura");
    }
    if (zoom_ != 1.0F) {
        info += "   ·   " + std::to_string(static_cast<int>(std::lround(zoom_ * 100.0F))) + " %";
    }
    if (!reading_mode_) {
        chrome_.draw_statusbar(canvas, width, height, theme_, status, info);
    }

    // Reading progress: a thin line over the document.
    const float hidden = content_height() - vp.height;
    if (hidden > 1.0F) {
        const float read = std::clamp(tab.scroll_offset / hidden, 0.0F, 1.0F);
        SkPaint line;
        line.setColor(theme_.chrome_accent_color);
        canvas->drawRect(SkRect::MakeXYWH(vp.x, vp.y, vp.width * read, 2.0F), line);
    }

    // Scrollbar.
    const render::Thumb thumb =
        render::scrollbar_thumb(vp.height, content_height(), tab.scroll_offset);
    if (thumb.visible) {
        SkPaint bar;
        bar.setAntiAlias(true);
        const bool active = dragging_thumb_ || hover_scrollbar_;
        bar.setColor(SkColorSetA(theme_.text_color, active ? 140 : 70));
        const float thickness = active ? 8.0F : 6.0F;
        canvas->drawRoundRect(SkRect::MakeXYWH(vp.x + vp.width - thickness - 3.0F, vp.y + thumb.top,
                                               thickness, thumb.height),
                              thickness / 2.0F, thickness / 2.0F, bar);
    }

    custom_menu_.draw_dropdown(canvas, width, theme_);
    draw_diagram(canvas);
    find_bar_.draw(canvas, theme_, width, vp.y, match_index_, match_count());
    context_menu_.draw(canvas, theme_);
    if (!reading_mode_ && !modal()) {
        toolbar_.draw_tooltip(canvas, width, theme_);
    }
    palette_.draw(canvas, width, height, theme_);
    if (!notice_.empty()) {
        chrome_.draw_toast(canvas, width, height, theme_, notice_, notice_fade_);
    }
    if (file_dialog_) {
        file_dialog_->draw(canvas, width, height, theme_);
    }
    if (message_dialog_) {
        message_dialog_->draw(canvas, width, height, theme_);
    }

    // Input methods compose in whichever field has the keyboard.
    std::optional<ui::TextSpot> spot;
    if (file_dialog_) {
        spot = file_dialog_->text_spot();
    } else if (palette_.visible()) {
        spot = palette_.text_spot();
    } else if (find_bar_.focused()) {
        spot = find_bar_.text_spot();
    } else if (const auto& caret = document_renderer_.drawn_caret();
               caret && chrome_.view_mode() != ui::ViewMode::Preview) {
        spot = ui::TextSpot{SkRect::MakeXYWH(vp.x, vp.y + caret->y(), vp.width, caret->height()),
                            caret->x()};
    }
    if (spot && !message_dialog_) {
        window_.set_text_input_area(
            static_cast<int>(spot->field.x()), static_cast<int>(spot->field.y()),
            static_cast<int>(spot->field.width()), static_cast<int>(spot->field.height()),
            static_cast<int>(spot->caret));
    }
    canvas->restore();
    tabs_moved_ = false;
}

}  // namespace vellum::app
