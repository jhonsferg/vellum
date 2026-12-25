// SPDX-License-Identifier: MIT
// Split view: the editor on the left and the document on the right.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>

#include "app/application.h"
#include "editor/outline.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "render/document_renderer.h"
#include "render/scrolling.h"

namespace vellum::app {

namespace {

constexpr uint64_t kPreviewDelayMs = 150;  // without keystrokes before laying out again
constexpr float kMinPane = 260.0F;

// Letters and digits only, to compare a written title with the laid-out one.
std::string plain(std::string_view title) {
    std::string out;
    for (const char c : title) {
        const auto byte = static_cast<unsigned char>(c);
        if (std::isalnum(byte) != 0 || byte >= 0x80) {
            out += static_cast<char>(std::tolower(byte));
        }
    }
    return out;
}

}  // namespace

bool Application::split_visible() const {
    return split_ && chrome_.view_mode() == ui::ViewMode::Edit && !reading_mode_ &&
           static_cast<float>(gpu_context_.width()) >= 2.0F * kMinPane;
}

render::ContentViewport Application::preview_viewport() const {
    render::ContentViewport vp = compute_viewport();
    vp.x += vp.width + 1.0F;
    vp.width = static_cast<float>(gpu_context_.width()) - vp.x;
    return vp;
}

// View, split or editor.
void Application::show_mode(ui::Chrome::Segment segment) {
    using Segment = ui::Chrome::Segment;
    const bool edit = chrome_.view_mode() == ui::ViewMode::Edit;
    split_ = segment == Segment::Split;
    chrome_.set_split(split_);
    if (edit != (segment != Segment::Preview)) {
        toggle_view();
    } else if (edit) {
        preview_key_ = {};
        relayout();
    }
    needs_redraw_ = true;
}

// Lays the document out on the right half, with its own margins.
void Application::update_preview() {
    DocumentTab& tab = active_tab();
    if (tab.stale) {
        tab.reparse();
    }
    const float width = preview_viewport().width;
    preview_theme_ = theme_;
    preview_theme_.margin_x = config_.margin;
    if (config_.reading_width > 0.0F) {
        preview_theme_.margin_x =
            std::max(config_.margin, std::floor((width - (config_.reading_width * zoom_)) / 2.0F));
    }
    tab.paragraph_builder.update(*tab.document, preview_theme_,
                                 width - (2.0F * preview_theme_.margin_x), base_dir(tab));
    preview_key_ = {tab.id, tab.revision};
    map_headings();
    sync_preview();
}

// Which block of the view each heading of the text is. Computed when laying out:
// walking the document on every scroll step would be too much.
void Application::map_headings() {
    DocumentTab& tab = active_tab();
    const std::string_view text = tab.text_buffer.content();
    auto& builder = tab.paragraph_builder;
    heading_map_.clear();
    size_t block = 0;
    for (const editor::Heading& heading : editor::outline(text)) {
        const std::string wanted = plain(heading.title);
        for (size_t i = block; i < builder.blocks().size(); ++i) {
            if (builder.blocks()[i].heading_level != heading.level) {
                continue;
            }
            builder.ensure_text(i, i);
            if (plain(builder.blocks()[i].text) == wanted) {
                heading_map_.emplace_back(heading.offset, i);
                block = i + 1;
                break;
            }
        }
    }
}

// Heights that correspond in the editor and the view around `value` (the
// editor's, or the view's if `from_preview`).
std::vector<std::pair<float, float>> Application::scroll_pairs(float value, bool from_preview) {
    DocumentTab& tab = active_tab();
    const std::string_view text = tab.text_buffer.content();
    const auto& blocks = tab.paragraph_builder.blocks();
    const float view = compute_viewport().height;
    const float source_end = std::max(content_height() - view, 0.0F);
    const float preview_end = std::max(tab.paragraph_builder.content_height() - view, 0.0F);
    const auto at = [&](size_t i) {
        const auto [offset, block] = heading_map_[i];
        const float y =
            document_renderer_
                .edit_caret_rect(theme_, content_width(), text, std::min(offset, text.size()))
                .top();
        return std::pair<float, float>(y, block < blocks.size() ? blocks[block].top : preview_end);
    };
    // The stretch between the two headings around the point is enough.
    size_t low = 0;
    size_t high = heading_map_.size();
    while (low < high) {
        const size_t middle = (low + high) / 2;
        const auto pair = at(middle);
        if ((from_preview ? pair.second : pair.first) <= value) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    std::vector<std::pair<float, float>> pairs{{0.0F, 0.0F}};
    for (size_t i = low > 0 ? low - 1 : 0; i < std::min(low + 1, heading_map_.size()); ++i) {
        const auto pair = at(i);
        if (pair.first <= source_end && pair.second <= preview_end) {
            pairs.push_back(pair);
        }
    }
    // The ends correspond too.
    if (low + 1 >= heading_map_.size() || pairs.size() == 1) {
        pairs.emplace_back(std::max(source_end, pairs.back().first),
                           std::max(preview_end, pairs.back().second));
    }
    return pairs;
}

// The view follows the editor.
void Application::sync_preview() {
    set_preview_scroll(render::map_position(scroll_pairs(active_tab().scroll_offset, false),
                                            active_tab().scroll_offset));
    synced_offset_ = active_tab().scroll_offset;
}

void Application::set_preview_scroll(float offset) {
    auto& builder = active_tab().paragraph_builder;
    const float view = compute_viewport().height;
    const float wanted = std::clamp(offset, 0.0F, std::max(builder.content_height() - view, 0.0F));
    const float adjusted = builder.ensure(wanted, view);
    preview_scroll_ = std::clamp(adjusted, 0.0F, std::max(builder.content_height() - view, 0.0F));
    needs_redraw_ = true;
}

// The wheel over the view moves both.
void Application::scroll_preview(float delta) {
    set_preview_scroll(preview_scroll_ + delta);
    std::vector<std::pair<float, float>> inverse;
    for (const auto& [source, preview] : scroll_pairs(preview_scroll_, true)) {
        inverse.emplace_back(preview, source);
    }
    auto& tab = active_tab();
    const float max_scroll = std::max(content_height() - compute_viewport().height, 0.0F);
    tab.scroll_offset =
        std::clamp(render::map_position(inverse, preview_scroll_), 0.0F, max_scroll);
    synced_offset_ = tab.scroll_offset;
    animating_ = false;
}

// Before painting: after typing wait for a pause; when scrolling, follow.
void Application::tick_preview() {
    if (!split_visible()) {
        return;
    }
    const DocumentTab& tab = active_tab();
    const std::pair<uint64_t, uint64_t> key{tab.id, tab.revision};
    if (key != preview_key_) {
        const uint64_t now = SDL_GetTicks();
        if (key != pending_key_) {
            pending_key_ = key;
            pending_since_ms_ = now;
        }
        if (key.first != preview_key_.first || now - pending_since_ms_ >= kPreviewDelayMs) {
            update_preview();
        }
    } else if (tab.scroll_offset != synced_offset_) {
        sync_preview();
    }
}

void Application::draw_preview_pane(SkCanvas* canvas) {
    const render::ContentViewport vp = preview_viewport();
    DocumentTab& tab = active_tab();
    canvas->save();
    canvas->clipRect(SkRect::MakeXYWH(vp.x, vp.y, vp.width, vp.height));
    canvas->translate(vp.x, vp.y);
    document_renderer_.draw_preview(canvas, tab.paragraph_builder, preview_theme_, preview_scroll_,
                                    vp.height, {}, nullptr, 0);
    canvas->restore();
    SkPaint line;
    line.setColor(theme_.chrome_border_color);
    canvas->drawRect(SkRect::MakeXYWH(vp.x - 1.0F, vp.y, 1.0F, vp.height), line);
}

}  // namespace vellum::app
