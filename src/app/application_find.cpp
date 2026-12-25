// SPDX-License-Identifier: MIT
// Find and replace.
#include <SDL3/SDL.h>

#include <algorithm>

#include "app/application.h"
#include "editor/utf8.h"
#include "i18n/i18n.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "platform/clipboard.h"
#include "render/scrolling.h"

namespace vellum::app {

namespace utf8 = vellum::editor::utf8;
using Part = ui::FindBar::Part;

void Application::open_find(bool replace) {
    // Replacing only makes sense in the editor.
    if (replace && chrome_.view_mode() != ui::ViewMode::Edit) {
        toggle_view();
    }
    std::string selected;
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        selected = active_tab().selection_text();
    } else if (selection_.active) {
        selected =
            render::DocumentRenderer::selected_text(active_tab().paragraph_builder, selection_);
    }
    if (!selected.empty() && selected.size() < 200 && selected.find('\n') == std::string::npos) {
        find_bar_.set_query(selected);
    }
    find_bar_.open(replace);
    find_key_ = {};
    refresh_matches(true);
}

void Application::close_find() {
    find_bar_.close();
    matches_.clear();
    edit_matches_.clear();
    needs_redraw_ = true;
}

size_t Application::match_count() const {
    return chrome_.view_mode() == ui::ViewMode::Edit ? edit_matches_.size() : matches_.size();
}

// Recomputes if the search, the document, the tab or the view changed.
void Application::refresh_matches(bool reveal) {
    if (!find_bar_.visible() || tabs_.empty()) {
        return;
    }
    DocumentTab& tab = active_tab();
    const bool edit = chrome_.view_mode() == ui::ViewMode::Edit;
    const FindKey key{tab.id, tab.revision, edit, find_bar_.query()};
    if (key == find_key_) {
        return;
    }
    find_key_ = key;
    matches_.clear();
    edit_matches_.clear();
    match_index_ = 0;
    if (edit) {
        edit_matches_ = editor::find_all(tab.text_buffer.content(), find_bar_.query());
        // The first one from the cursor on.
        const size_t from = tab.cursor.selection_start();
        const auto next = std::ranges::find_if(
            edit_matches_, [&](const editor::Range& r) { return r.start >= from; });
        if (next != edit_matches_.end()) {
            match_index_ = static_cast<size_t>(next - edit_matches_.begin());
        }
    } else if (!find_bar_.query().empty()) {
        auto& builder = tab.paragraph_builder;
        const auto& blocks = builder.blocks();
        if (!blocks.empty()) {
            // Also the text of what has not been laid out yet.
            builder.ensure_text(0, blocks.size() - 1);
        }
        const size_t top = render::first_block_below(blocks, tab.scroll_offset);
        bool placed = false;
        for (size_t i = 0; i < blocks.size() && matches_.size() < 20000; ++i) {
            for (const editor::Range& range : editor::find_all(blocks[i].text, find_bar_.query())) {
                if (!placed && i >= top) {
                    match_index_ = matches_.size();
                    placed = true;
                }
                matches_.push_back({static_cast<int>(i), range.start, range.end});
            }
        }
    }
    if (reveal) {
        reveal_match();
    }
    needs_redraw_ = true;
}

void Application::reveal_match() {
    if (match_index_ >= match_count()) {
        return;
    }
    DocumentTab& tab = active_tab();
    const float view = compute_viewport().height;
    float y = 0.0F;
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        y = document_renderer_
                .edit_caret_rect(theme_, content_width(), tab.text_buffer.content(),
                                 edit_matches_[match_index_].start)
                .top();
    } else {
        const render::TextMatch& match = matches_[match_index_];
        const auto block_of = [&]() -> const render::ParagraphBlock& {
            return tab.paragraph_builder.blocks()[static_cast<size_t>(match.block)];
        };
        // First up to the block, so that it is built; then up to the line.
        scroll_to(block_of().top - (view / 3.0F));
        const render::ParagraphBlock& block = block_of();
        y = block.top;
        if (block.paragraph) {
            const auto boxes = block.paragraph->getRectsForRange(
                static_cast<unsigned>(
                    utf8::utf16_length(std::string_view(block.text).substr(0, match.start))),
                static_cast<unsigned>(
                    utf8::utf16_length(std::string_view(block.text).substr(0, match.end))),
                skia::textlayout::RectHeightStyle::kMax, skia::textlayout::RectWidthStyle::kTight);
            if (!boxes.empty()) {
                y += boxes.front().rect.top();
            }
        }
    }
    // If it is already comfortably visible, nothing moves.
    if (y < tab.scroll_offset + 60.0F || y > tab.scroll_offset + view - 40.0F) {
        scroll_to(y - (view / 3.0F));
    }
}

void Application::step_match(int direction) {
    refresh_matches(false);
    const size_t count = match_count();
    if (count == 0) {
        return;
    }
    match_index_ = (match_index_ + (direction > 0 ? 1 : count - 1)) % count;
    reveal_match();
    needs_redraw_ = true;
}

void Application::replace_current() {
    refresh_matches(false);
    if (chrome_.view_mode() != ui::ViewMode::Edit || match_index_ >= edit_matches_.size()) {
        return;
    }
    const editor::Range range = edit_matches_[match_index_];
    const std::string with = find_bar_.replacement();
    DocumentTab& tab = active_tab();
    tab.replace_range(range.start, range.end, with);
    after_edit();
    // Continue with the next one, without revisiting what was just inserted.
    tab.move_cursor(range.start + with.size(), false);
    refresh_matches(true);
}

void Application::replace_all() {
    refresh_matches(false);
    if (chrome_.view_mode() != ui::ViewMode::Edit || edit_matches_.empty()) {
        return;
    }
    DocumentTab& tab = active_tab();
    const std::string_view text = tab.text_buffer.content();
    const size_t first = edit_matches_.front().start;
    const size_t last = edit_matches_.back().end;
    // A single range, from the first to the last: a single undo step.
    std::string out;
    size_t done = first;
    for (const editor::Range& range : edit_matches_) {
        out.append(text.substr(done, range.start - done));
        out += find_bar_.replacement();
        done = range.end;
    }
    const size_t count = edit_matches_.size();
    tab.replace_range(first, last, out);
    after_edit();
    refresh_matches(false);
    notify(std::to_string(count) + tr(" reemplazos (Ctrl+Z los deshace)"));
}

// Keys while typing in the bar. true if the key is consumed.
bool Application::find_key(const platform::InputEvent& event) {
    const auto key = static_cast<SDL_Keycode>(event.key_code);
    if (key == SDLK_F3) {
        step_match(event.shift ? -1 : 1);
        return true;
    }
    if (!find_bar_.visible()) {
        return false;
    }
    if (key == SDLK_ESCAPE) {
        close_find();
        return true;
    }
    if (!find_bar_.focused()) {
        return false;
    }
    if (event.ctrl) {
        if (key == SDLK_V) {
            if (find_bar_.type(platform::Clipboard::get_text())) {
                refresh_matches(true);
            }
            return true;
        }
        return false;
    }
    switch (key) {
        case SDLK_RETURN:
        case SDLK_KP_ENTER:
            step_match(event.shift ? -1 : 1);
            return true;
        case SDLK_TAB:
            find_bar_.switch_field();
            return true;
        case SDLK_BACKSPACE:
            if (find_bar_.backspace()) {
                refresh_matches(true);
            }
            return true;
        case SDLK_UP:
        case SDLK_DOWN:
        case SDLK_PAGEUP:
        case SDLK_PAGEDOWN:
            return false;  // they keep scrolling the document
        default:
            return true;  // the text arrives separately; do not move the cursor
    }
}

bool Application::find_click(float x, float y) {
    switch (const Part part = find_bar_.hit(x, y)) {
        case Part::Outside:
            find_bar_.unfocus();
            return false;
        case Part::Query:
        case Part::Replacement:
            find_bar_.focus(part);
            break;
        case Part::Previous:
            step_match(-1);
            break;
        case Part::Next:
            step_match(1);
            break;
        case Part::Close:
            close_find();
            break;
        case Part::One:
            replace_current();
            break;
        case Part::All:
            replace_all();
            break;
        case Part::Panel:
            break;
    }
    return true;
}

}  // namespace vellum::app
