// SPDX-License-Identifier: MIT
// Mouse, keyboard and links.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "app/application.h"
#include "app/links.h"
#include "editor/table.h"
#include "editor/text_ops.h"
#include "editor/utf8.h"
#include "render/scrolling.h"

namespace vellum::app {

namespace utf8 = vellum::editor::utf8;

namespace {

constexpr float kScrollbarHit = 14.0F;  // sensitive width of the scrollbar

}  // namespace

// ─── Events ──────────────────────────────────────────────────────

// Highlights what is under the mouse and shows the full path of the tab.
void Application::update_tab_hover(float x, float y) {
    const ui::Chrome::TabHit hit =
        reading_mode_ ? ui::Chrome::TabHit{} : chrome_.hit_test_tabs(x, y);
    tab_path_ = hit.index < tabs_.size() ? tabs_[hit.index].file_path : std::string();
    needs_redraw_ = chrome_.set_hover_tab(hit) || needs_redraw_;
}

void Application::handle_event(const platform::InputEvent& event) {
    if (modal()) {
        modal_event(event);
        return;
    }
    if (palette_event(event) || diagram_event(event)) {
        return;
    }
    using platform::InputEventType;
    switch (event.type) {
        case InputEventType::Quit:
            request_quit();
            break;
        case InputEventType::WindowResized:
            resize_pending_ = true;
            resize_width_ = event.width;
            resize_height_ = event.height;
            break;
        case InputEventType::ThemeChanged:
            if (config_.theme == ThemeMode::System) {
                apply_config();
            }
            break;
        case InputEventType::FocusGained:
            files_.refresh();  // there may be new or deleted files
            load_config();
            reload_changed_images();
            relayout();
            check_external_changes();
            break;
        case InputEventType::FileDropped:
            if (!event.text.empty()) {
                // An image dropped on the editor is inserted; anything else is opened.
                if (chrome_.view_mode() == ui::ViewMode::Edit && is_image_file(event.text)) {
                    insert_image_reference(event.text);
                } else {
                    open_file_as_tab(event.text);
                }
            }
            break;
        case InputEventType::MouseWheel:
            context_menu_.close();
            if (outline_visible() && mouse_x_ < ui::OutlinePanel::kWidth) {
                outline_.scroll(-event.scroll_y * 60.0F);
                needs_redraw_ = true;
                break;
            }
            if (!event.ctrl && !reading_mode_ && mouse_y_ >= ui::kTabsTop &&
                mouse_y_ < ui::kTabsTop + ui::kTabBarHeight) {
                // Wheel over the tabs: go to the previous or next one.
                const size_t next = event.scroll_y > 0.0F
                                        ? active_tab_index_ - std::min<size_t>(active_tab_index_, 1)
                                        : std::min(active_tab_index_ + 1, tabs_.size() - 1);
                if (next != active_tab_index_) {
                    activate_tab(next);
                }
            } else if (event.ctrl) {
                set_zoom(zoom_ * (event.scroll_y > 0.0F ? 1.1F : 1.0F / 1.1F));
            } else if (split_visible() && mouse_x_ >= preview_viewport().x) {
                scroll_preview(-event.scroll_y * 3.0F * theme_.base_font_size);
            } else {
                scroll_smooth(-event.scroll_y * 3.0F * theme_.base_font_size);
            }
            break;
        case InputEventType::MouseButtonDown:
            if (context_menu_.visible()) {
                // Any click closes the menu; only the left one acts.
                const int action = context_menu_.hit(event.mouse_x, event.mouse_y);
                context_menu_.close();
                if (event.mouse_button == 1) {
                    run_tab_action(action);
                    break;
                }
            }
            if (event.mouse_button == 4 || event.mouse_button == 5) {
                navigate(event.mouse_button == 4 ? -1 : 1);  // side buttons
            } else if (event.mouse_button == 3) {
                const auto hit = reading_mode_
                                     ? ui::Chrome::TabHit{}
                                     : chrome_.hit_test_tabs(event.mouse_x, event.mouse_y);
                if (hit.index < tabs_.size()) {
                    open_tab_menu(hit.index, event.mouse_x, event.mouse_y);
                } else {
                    open_document_menu(event.mouse_x, event.mouse_y);
                }
            } else if (event.mouse_button == 1) {
                handle_mouse_down(event.mouse_x, event.mouse_y, event.clicks);
            } else if (event.mouse_button == 2 && !reading_mode_) {
                // Middle button on a tab: close it.
                const auto hit = chrome_.hit_test_tabs(event.mouse_x, event.mouse_y);
                if (hit.index != SIZE_MAX) {
                    close_tab(hit.index);
                    update_tab_hover(event.mouse_x, event.mouse_y);
                }
            }
            break;
        case InputEventType::MouseMove:
            handle_mouse_move(event.mouse_x, event.mouse_y);
            break;
        case InputEventType::MouseButtonUp:
            dragging_thumb_ = false;
            dragged_tab_.reset();
            selecting_unit_ = false;
            if (event.mouse_button == 1 && selecting_) {
                selecting_ = false;
                const bool click = std::abs(event.mouse_x - press_x_) < 4.0F &&
                                   std::abs(event.mouse_y - press_y_) < 4.0F;
                if (click && select_unit_ == 1 && chrome_.view_mode() == ui::ViewMode::Preview) {
                    // A click without dragging follows the link.
                    selection_ = {};
                    const render::ContentViewport vp = compute_viewport();
                    follow_link(render::DocumentRenderer::link_at(
                        active_tab().paragraph_builder, theme_, event.mouse_x - vp.x,
                        event.mouse_y - vp.y + active_tab().scroll_offset));
                }
            }
            break;
        case InputEventType::TextInput:
            if (find_bar_.focused()) {
                if (find_bar_.type(event.text)) {
                    refresh_matches(true);
                }
            } else if (chrome_.view_mode() == ui::ViewMode::Edit) {
                active_tab().insert_text(event.text);
                after_edit();
            }
            break;
        case InputEventType::KeyDown:
            handle_key(event);
            break;
        default:
            break;
    }
}

// Double click: word; triple: line (editor) or block (preview). Dragging grows
// the selection in those same units from the first one.
void Application::select_unit(float local_x, float local_y) {
    DocumentTab& tab = active_tab();
    const bool extending = !selecting_unit_;
    selecting_unit_ = true;
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        const std::string_view text = tab.text_buffer.content();
        const size_t at =
            document_renderer_.edit_position_at(theme_, content_width(), text, local_x, local_y);
        editor::Range unit = editor::word_at(text, at);
        if (select_unit_ == 3) {
            unit = {editor::line_start(text, at),
                    std::min(editor::line_end(text, at) + 1, text.size())};
        }
        if (extending) {
            unit_start_ = unit;
        }
        const bool backwards = unit.start < unit_start_.start;
        tab.move_cursor(backwards ? unit_start_.end : unit_start_.start, false);
        tab.move_cursor(backwards ? unit.start : std::max(unit.end, unit_start_.end), true);
        return;
    }
    const auto at =
        render::DocumentRenderer::hit_test(tab.paragraph_builder, theme_, local_x, local_y);
    const auto& blocks = tab.paragraph_builder.blocks();
    if (at.block < 0 || static_cast<size_t>(at.block) >= blocks.size()) {
        return;
    }
    const std::string_view text = blocks[static_cast<size_t>(at.block)].text;
    editor::Range unit{0, text.size()};
    if (select_unit_ == 2) {
        unit = editor::word_at(text, utf8::byte_offset(text, at.glyph));
    }
    render::SelectionInfo found{unit.start != unit.end, at.block,
                                utf8::utf16_length(text.substr(0, unit.start)), at.block,
                                utf8::utf16_length(text.substr(0, unit.end))};
    if (extending) {
        unit_selection_ = found;
    } else if (found.start_block > unit_selection_.end_block ||
               (found.start_block == unit_selection_.end_block &&
                found.start_glyph >= unit_selection_.start_glyph)) {
        found.start_block = unit_selection_.start_block;
        found.start_glyph = unit_selection_.start_glyph;
        found.active = true;
    } else {
        found.end_block = unit_selection_.end_block;
        found.end_glyph = unit_selection_.end_glyph;
        found.active = true;
    }
    selection_ = found;
}

void Application::handle_mouse_down(float x, float y, int clicks) {
    const auto width = static_cast<float>(gpu_context_.width());
    if (find_click(x, y)) {
        return;
    }
    // In reading mode there are no bars to click.
    if (!reading_mode_) {
        if (custom_menu_.handle_click(x, y, width)) {
            return;
        }
        if (const auto tool = ui::Toolbar::hit(x, y, width)) {
            run_tool(*tool);
            return;
        }
        if (const auto segment = ui::Chrome::hit_test_mode(x, y, width)) {
            show_mode(*segment);
            return;
        }

        using Part = ui::Chrome::TabHit::Part;
        const ui::Chrome::TabHit hit = chrome_.hit_test_tabs(x, y);
        if (hit.part == Part::Close) {
            close_tab(hit.index);
        } else if (hit.part == Part::Tab) {
            dragged_tab_ = hit.index;
            tab_press_x_ = x;
            activate_tab(hit.index);
        } else if (hit.part == Part::NewTab) {
            add_tab("", {});
        }
        if (hit.part != Part::None) {
            update_tab_hover(x, y);
            return;
        }
    }

    const render::ContentViewport vp = compute_viewport();
    if (y < vp.y || y >= vp.y + vp.height) {
        return;
    }
    auto& tab = active_tab();
    // On the view half, a click follows the link.
    if (split_visible() && x >= vp.x + vp.width) {
        const render::ContentViewport right = preview_viewport();
        follow_link(render::DocumentRenderer::link_at(tab.paragraph_builder, preview_theme_,
                                                      x - right.x, y - right.y + preview_scroll_));
        return;
    }
    const render::Thumb thumb =
        render::scrollbar_thumb(vp.height, content_height(), tab.scroll_offset);
    if (x < vp.x) {
        if (const auto section = outline_.section_at(x, y)) {
            if (*section != outline_.section()) {
                show_panel(*section);
            }
        } else if (const int entry = outline_.hit(x, y); entry >= 0) {
            panel_click(static_cast<size_t>(entry));
        }
        return;
    }
    if (thumb.visible && x >= vp.x + vp.width - kScrollbarHit) {
        // Dragging starts on the thumb; outside it, jump to that point.
        const float local = y - vp.y;
        const bool on_thumb = local >= thumb.top && local <= thumb.top + thumb.height;
        thumb_grab_ = on_thumb ? local - thumb.top : thumb.height / 2.0F;
        dragging_thumb_ = true;
        scroll_to(render::offset_for_thumb(vp.height, content_height(), local - thumb_grab_));
        return;
    }
    const float local_x = x - vp.x;
    const float local_y = y - vp.y + tab.scroll_offset;
    selecting_ = true;
    press_x_ = x;
    press_y_ = y;
    select_unit_ = std::min(clicks, 3);
    if (clicks == 2 && chrome_.view_mode() == ui::ViewMode::Preview &&
        open_diagram(local_x, local_y)) {
        return;
    }
    if (select_unit_ > 1) {
        select_unit(local_x, local_y);
        return;
    }
    if (chrome_.view_mode() == ui::ViewMode::Preview) {
        const auto at =
            render::DocumentRenderer::hit_test(tab.paragraph_builder, theme_, local_x, local_y);
        selection_ = {false, at.block, at.glyph, at.block, at.glyph};
    } else {
        // A click on a drawn box ticks or unticks it.
        if (const auto box = document_renderer_.task_box_at(
                theme_, content_width(), tab.text_buffer.content(), local_x, local_y)) {
            const size_t cursor = tab.cursor.position;
            const char mark = tab.text_buffer.content()[*box];
            tab.replace_range(*box, *box + 1, mark == ' ' ? "x" : " ");
            tab.move_cursor(cursor, false);
            selecting_ = false;
            after_edit();
            return;
        }
        tab.move_cursor(document_renderer_.edit_position_at(
                            theme_, content_width(), tab.text_buffer.content(), local_x, local_y),
                        false);
        reveal_caret();
    }
}

void Application::handle_mouse_move(float x, float y) {
    mouse_x_ = x;
    mouse_y_ = y;
    if (context_menu_.visible()) {
        needs_redraw_ = context_menu_.hover(x, y) || needs_redraw_;
        return;
    }
    if (dragged_tab_) {
        drag_tab(x);
        return;
    }
    custom_menu_.handle_mouse_move(x, y);
    if (!reading_mode_ && !custom_menu_.is_open()) {
        needs_redraw_ =
            toolbar_.hover(x, y, static_cast<float>(gpu_context_.width())) || needs_redraw_;
    } else {
        toolbar_.leave();
    }
    // What lies under an open menu does not react to the pointer.
    const bool covered = custom_menu_.is_open();
    update_tab_hover(covered ? -1.0F : x, covered ? -1.0F : y);
    const render::ContentViewport vp = compute_viewport();
    if (dragging_thumb_) {
        scroll_to(render::offset_for_thumb(vp.height, content_height(), y - vp.y - thumb_grab_));
        return;
    }
    update_hover(x, y);
    if (!selecting_) {
        return;
    }
    auto& tab = active_tab();
    const float local_x = x - vp.x;
    const float local_y = y - vp.y + tab.scroll_offset;
    if (select_unit_ > 1) {
        select_unit(local_x, local_y);
    } else if (chrome_.view_mode() == ui::ViewMode::Preview) {
        const auto at =
            render::DocumentRenderer::hit_test(tab.paragraph_builder, theme_, local_x, local_y);
        selection_.end_block = at.block;
        selection_.end_glyph = at.glyph;
        selection_.active =
            selection_.start_block != at.block || selection_.start_glyph != at.glyph;
    } else {
        tab.move_cursor(document_renderer_.edit_position_at(
                            theme_, content_width(), tab.text_buffer.content(), local_x, local_y),
                        true);
    }
}

// Pointer shape and status bar according to what is under the mouse.
void Application::update_hover(float x, float y) {
    const render::ContentViewport vp = compute_viewport();
    const bool inside = y >= vp.y && y < vp.y + vp.height && !custom_menu_.is_open() &&
                        !(split_visible() && x >= vp.x + vp.width);
    hover_scrollbar_ = inside && x >= vp.x + vp.width - kScrollbarHit;
    if (outline_visible()) {
        const bool covered = custom_menu_.is_open();
        needs_redraw_ = outline_.hover(covered ? -1.0F : x, covered ? -1.0F : y) || needs_redraw_;
        if (inside && x < vp.x) {
            hover_url_.clear();
            set_cursor_shape(outline_.hit(x, y) >= 0 || outline_.section_at(x, y)
                                 ? SDL_SYSTEM_CURSOR_POINTER
                                 : SDL_SYSTEM_CURSOR_DEFAULT);
            return;
        }
    }
    hover_url_.clear();
    const bool preview = chrome_.view_mode() == ui::ViewMode::Preview;
    if (inside && !hover_scrollbar_ && preview && !selecting_) {
        hover_url_ =
            render::DocumentRenderer::link_at(active_tab().paragraph_builder, theme_, x - vp.x,
                                              y - vp.y + active_tab().scroll_offset);
    }
    set_cursor_shape(!hover_url_.empty()           ? SDL_SYSTEM_CURSOR_POINTER
                     : inside && !hover_scrollbar_ ? SDL_SYSTEM_CURSOR_TEXT
                                                   : SDL_SYSTEM_CURSOR_DEFAULT);
}

void Application::set_cursor_shape(int shape) {
    if (shape == cursor_shape_) {
        return;
    }
    SDL_Cursor*& cursor = cursors_[static_cast<size_t>(shape)];
    if (cursor == nullptr) {
        cursor = SDL_CreateSystemCursor(static_cast<SDL_SystemCursor>(shape));
    }
    if (cursor != nullptr && SDL_SetCursor(cursor)) {
        cursor_shape_ = shape;
    }
}

void Application::open_external(const std::string& url) {
#ifdef VELLUM_ENABLE_SCRIPTING
    // The browser is not launched in tests.
    if (std::getenv("VELLUM_SCRIPT") != nullptr) {
        std::printf("open: %s\n", url.c_str());
        std::fflush(stdout);
        return;
    }
#endif
    if (!SDL_OpenURL(url.c_str())) {
        std::fprintf(stderr, "vellum: no se pudo abrir %s: %s\n", url.c_str(), SDL_GetError());
    }
}

void Application::follow_link(const std::string& url) {
    if (url.empty()) {
        return;  // click outside a link
    }
    const auto scroll_to_heading = [this](const std::string& slug) {
        const int block = slug.starts_with("fn-") || slug.starts_with("fnref-")
                              ? find_footnote(slug)
                              : active_tab().paragraph_builder.find_heading(slug);
        if (block >= 0) {
            scroll_to_block(static_cast<size_t>(block));
        }
    };
    const LinkTarget target = resolve_link(url, base_dir(active_tab()));
    switch (target.kind) {
        case LinkTarget::Kind::Anchor:
            history_.visit(here());
            scroll_to_heading(target.value);
            break;
        case LinkTarget::Kind::Web:
            open_external(target.value);
            break;
        case LinkTarget::Kind::External:
            open_external(file_url(target.value));
            break;
        case LinkTarget::Kind::Document:
        case LinkTarget::Kind::Directory:
            history_.visit(here());
            open_file_as_tab(target.value);
            if (!target.anchor.empty() && active_tab().file_path == target.value) {
                scroll_to_heading(target.anchor);
            }
            break;
        case LinkTarget::Kind::None:
            std::fprintf(stderr, "vellum: enlace no abierto: %s\n", url.c_str());
            break;
    }
}

void Application::handle_key(const platform::InputEvent& event) {
    const auto key = static_cast<SDL_Keycode>(event.key_code);
    if (event.alt && (key == SDLK_LEFT || key == SDLK_RIGHT)) {
        navigate(key == SDLK_LEFT ? -1 : 1);
        return;
    }
    if (key == SDLK_F7) {
        toggle_focus_mode();
        return;
    }
    if (key == SDLK_F6) {
        toggle_live_editing();
        return;
    }
    if (key == SDLK_F9) {
        toggle_typewriter();
        return;
    }
    if (key == SDLK_F8) {
        show_mode(split_visible() ? ui::Chrome::Segment::Edit : ui::Chrome::Segment::Split);
        return;
    }
    if (key == SDLK_F11) {
        set_reading_mode(!reading_mode_);
        return;
    }
    if (event.ctrl && key == SDLK_K) {
        open_palette();
        return;
    }
    if (event.ctrl && event.shift && (key == SDLK_O || key == SDLK_D)) {
        show_panel(key == SDLK_O ? ui::OutlinePanel::Section::Outline
                                 : ui::OutlinePanel::Section::Files);
        return;
    }
    // Any key closes the right-click menu.
    if (context_menu_.visible()) {
        context_menu_.close();
        if (key == SDLK_ESCAPE) {
            return;
        }
    }
    if (custom_menu_.is_open()) {
        using Key = ui::CustomMenu::Key;
        switch (key) {
            case SDLK_UP:
                custom_menu_.handle_key(Key::Up);
                return;
            case SDLK_DOWN:
                custom_menu_.handle_key(Key::Down);
                return;
            case SDLK_LEFT:
                custom_menu_.handle_key(Key::Left);
                return;
            case SDLK_RIGHT:
                custom_menu_.handle_key(Key::Right);
                return;
            case SDLK_RETURN:
                custom_menu_.handle_key(Key::Activate);
                return;
            case SDLK_ESCAPE:
                custom_menu_.handle_key(Key::Close);
                return;
            default:
                custom_menu_.close_dropdown();
                break;
        }
    }
    if (find_key(event)) {
        return;
    }
    if (key == SDLK_ESCAPE) {
        if (reading_mode_ && !selection_.active) {
            set_reading_mode(false);
        }
        custom_menu_.close_dropdown();
        context_menu_.close();
        selection_ = {};
        return;
    }
    if (event.ctrl) {
        switch (key) {
            case SDLK_COMMA:
                open_config();
                break;
            case SDLK_F:
                event.shift ? open_folder_search() : open_find(false);
                break;
            case SDLK_H:
                open_find(true);
                break;
            case SDLK_N:
                add_tab("", {});
                break;
            case SDLK_T:
                if (event.shift) {
                    reopen_closed();
                }
                break;
            case SDLK_O:
                open_from_dialog();
                break;
            case SDLK_S:
                event.shift ? save_file_as() : save_file();
                break;
            case SDLK_W:
                close_tab(active_tab_index_);
                break;
            case SDLK_Q:
                request_quit();
                break;
            case SDLK_B:
                apply_format(ui::CustomMenu::Format::Bold);
                break;
            case SDLK_I:
                apply_format(ui::CustomMenu::Format::Italic);
                break;
            case SDLK_L:
                if (event.shift) {
                    apply_format(ui::CustomMenu::Format::Link);
                }
                break;
            case SDLK_P:
                print_document();
                break;
            case SDLK_E:
                if (event.shift) {
                    export_as("pdf");
                    break;
                }
                toggle_view();
                break;
            case SDLK_PLUS:
            case SDLK_EQUALS:
            case SDLK_KP_PLUS:
                set_zoom(zoom_ * 1.1F);
                break;
            case SDLK_MINUS:
            case SDLK_KP_MINUS:
                set_zoom(zoom_ / 1.1F);
                break;
            case SDLK_0:
            case SDLK_KP_0:
                set_zoom(1.0F);
                break;
            case SDLK_TAB:
                activate_tab((active_tab_index_ + (event.shift ? tabs_.size() - 1 : 1)) %
                             tabs_.size());
                break;
            case SDLK_A:
                select_all();
                break;
            case SDLK_C:
                copy();
                break;
            case SDLK_X:
                cut();
                break;
            case SDLK_V:
                paste();
                break;
            case SDLK_Z:
                event.shift ? redo() : undo();
                break;
            case SDLK_Y:
                redo();
                break;
            case SDLK_LEFT:
            case SDLK_RIGHT:
            case SDLK_HOME:
            case SDLK_END:
            case SDLK_BACKSPACE:
            case SDLK_DELETE:
                if (chrome_.view_mode() == ui::ViewMode::Edit) {
                    handle_edit_key(event);
                }
                break;
            default:
                break;
        }
        return;
    }
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        handle_edit_key(event);
        return;
    }
    // Navigation in the preview.
    const float page = compute_viewport().height * 0.9F;
    const float line = 3.0F * theme_.base_font_size;
    switch (key) {
        case SDLK_UP:
            scroll_smooth(-line);
            break;
        case SDLK_DOWN:
            scroll_smooth(line);
            break;
        case SDLK_PAGEUP:
            scroll_smooth(-page);
            break;
        case SDLK_PAGEDOWN:
        case SDLK_SPACE:
            scroll_smooth(event.shift ? -page : page);
            break;
        case SDLK_HOME:
            scroll_smooth(-content_height());
            break;
        case SDLK_END:
            scroll_smooth(content_height());
            break;
        default:
            break;
    }
}

void Application::handle_edit_key(const platform::InputEvent& event) {
    auto& tab = active_tab();
    const std::string_view text = tab.text_buffer.content();
    const size_t pos = tab.cursor.position;
    const auto vertical = [&](float delta) {
        const SkRect caret = document_renderer_.edit_caret_rect(theme_, content_width(), text, pos);
        // One line up or down starts from the edges of the cursor: rows do not all have
        // the same height. Pages start from the centre.
        const float y = std::abs(delta) > 2.0F * caret.height() ? caret.centerY() + delta
                        : delta > 0.0F                          ? caret.bottom() + 3.0F
                                                                : caret.top() - 3.0F;
        tab.move_cursor(
            document_renderer_.edit_position_at(theme_, content_width(), text, caret.left(), y),
            event.shift);
    };
    const float line = theme_.base_font_size * theme_.line_height_multiplier;

    const size_t from = tab.cursor.selection_start();
    const size_t to = tab.cursor.selection_end();
    // Deletes from the cursor to `target` if there is no selection.
    const auto erase_to = [&](size_t target) {
        if (!tab.delete_selection()) {
            tab.move_cursor(target, true);
            tab.delete_selection();
        }
    };

    switch (static_cast<SDL_Keycode>(event.key_code)) {
        case SDLK_RETURN:
        case SDLK_KP_ENTER: {
            if (event.shift || tab.cursor.has_selection()) {
                tab.insert_text("\n");
                break;
            }
            const editor::Edit edit = editor::newline_at(text, pos);
            if (edit.range.start == edit.range.end) {
                tab.insert_text(edit.text);
            } else {
                tab.replace_range(edit.range.start, edit.range.end, edit.text);
            }
            break;
        }
        case SDLK_TAB: {
            if (!tab.cursor.has_selection() ||
                text.substr(from, to - from).find('\n') == std::string_view::npos) {
                if (editor::in_table(text, pos)) {
                    edit_table(event.shift ? editor::TableOp::PreviousCell
                                           : editor::TableOp::NextCell);
                    return;
                }
            }
            const bool lines = text.substr(from, to - from).find('\n') != std::string_view::npos;
            if (!event.shift && !lines && !editor::is_list_line(text, pos)) {
                tab.insert_text("    ");
                break;
            }
            const editor::Edit edit = editor::indent_lines(text, from, to, event.shift);
            if (edit.text == text.substr(edit.range.start, edit.range.end - edit.range.start)) {
                return;
            }
            const size_t from_end = tab.text_buffer.size() - pos;  // before editing
            tab.replace_range(edit.range.start, edit.range.end, edit.text);
            const std::string_view now = tab.text_buffer.content();
            if (from != to) {
                // The affected lines stay selected, to repeat the command.
                tab.move_cursor(edit.range.start, false);
                tab.move_cursor(edit.range.start + edit.text.size(), true);
            } else {
                // The cursor stays at the same point of its line.
                const size_t target = now.size() > from_end ? now.size() - from_end : 0;
                tab.move_cursor(std::max(target, edit.range.start), false);
            }
            break;
        }
        case SDLK_BACKSPACE:
            event.ctrl ? erase_to(editor::word_left(text, pos)) : tab.delete_backward();
            break;
        case SDLK_DELETE:
            event.ctrl ? erase_to(editor::word_right(text, pos)) : tab.delete_forward();
            break;
        case SDLK_LEFT:
            tab.move_cursor(event.ctrl ? editor::word_left(text, pos) : utf8::prev(text, pos),
                            event.shift);
            break;
        case SDLK_RIGHT:
            tab.move_cursor(event.ctrl ? editor::word_right(text, pos) : utf8::next(text, pos),
                            event.shift);
            break;
        case SDLK_HOME:
            tab.move_cursor(event.ctrl ? 0 : editor::line_start(text, pos), event.shift);
            break;
        case SDLK_END:
            tab.move_cursor(event.ctrl ? text.size() : editor::line_end(text, pos), event.shift);
            break;
        case SDLK_UP:
            vertical(-line);
            break;
        case SDLK_DOWN:
            vertical(line);
            break;
        default:
            return;
    }
    after_edit();
}

}  // namespace vellum::app
