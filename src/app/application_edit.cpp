// SPDX-License-Identifier: MIT
// Editing actions and menus.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>

#include "app/application.h"
#include "editor/utf8.h"
#include "i18n/i18n.h"
#include "platform/clipboard.h"
#include "render/image_store.h"

namespace vellum::app {

namespace utf8 = vellum::editor::utf8;

// ─── Actions ─────────────────────────────────────────────────────

void Application::after_edit() {
    update_margin();  // the line number column may have grown
    reveal_caret();
}

void Application::toggle_view() {
    auto& tab = active_tab();
    const float view = compute_viewport().height;
    const float before = std::max(content_height() - view, 1.0F);
    const float ratio = tab.scroll_offset / before;

    // From split to view, keep what was visible on the right.
    const bool from_split = split_visible();
    chrome_.toggle_view_mode();
    update_margin();  // each mode has its own
    selection_ = {};
    selecting_ = false;
    hover_url_.clear();
    if (chrome_.view_mode() == ui::ViewMode::Preview) {
        if (tab.stale) {
            tab.reparse();
        }
        tab.paragraph_builder.update(*tab.document, theme_, content_width(), base_dir(tab));
    }
    const bool preview = chrome_.view_mode() == ui::ViewMode::Preview;
    scroll_to(from_split && preview ? preview_scroll_
                                    : ratio * std::max(content_height() - view, 0.0F));
    preview_key_ = {};
}

void Application::copy() {
    if (chrome_.view_mode() == ui::ViewMode::Preview && selection_.active) {
        const int first = std::min(selection_.start_block, selection_.end_block);
        const int last = std::max(selection_.start_block, selection_.end_block);
        active_tab().paragraph_builder.ensure_text(static_cast<size_t>(std::max(first, 0)),
                                                   static_cast<size_t>(std::max(last, 0)));
    }
    const std::string text =
        chrome_.view_mode() == ui::ViewMode::Preview
            ? render::DocumentRenderer::selected_text(active_tab().paragraph_builder, selection_)
            : active_tab().selection_text();
    if (!text.empty()) {
        platform::Clipboard::set_text(text);
    }
}

void Application::cut() {
    if (chrome_.view_mode() == ui::ViewMode::Edit && active_tab().cursor.has_selection()) {
        copy();
        active_tab().delete_selection();
        after_edit();
    }
}

void Application::paste() {
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        // Text before image: copying from a web page usually brings both.
        if (platform::Clipboard::get_text().empty() && paste_image()) {
            return;
        }
        std::string text = platform::Clipboard::get_text();
        std::erase(text, '\r');
        active_tab().insert_text(text);
        after_edit();
    }
}

void Application::select_all() {
    auto& tab = active_tab();
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        tab.cursor.selection_anchor = 0;
        tab.cursor.position = tab.text_buffer.size();
        return;
    }
    const auto& blocks = tab.paragraph_builder.blocks();
    if (!blocks.empty()) {
        // SIZE_MAX: up to the end, whether or not the last block is built.
        selection_ = {true, 0, 0, static_cast<int>(blocks.size()) - 1, SIZE_MAX};
    }
}

void Application::undo() {
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        active_tab().undo();
        after_edit();
    }
}

void Application::redo() {
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        active_tab().redo();
        after_edit();
    }
}

void Application::open_from_dialog() {
    const std::string path = choose_file(ui::FileDialog::Mode::Open, tr("Abrir documento"), {},
                                         {".md", ".markdown", ".mdown", ".txt"});
    if (!path.empty()) {
        open_file_as_tab(path);
    }
}

// ─── Menu callbacks ──────────────────────────────────────────────

void Application::setup_menu_callbacks() {
    custom_menu_.build_default_menu();

    ui::MenuCallbacks cb;
    cb.on_new = [this]() { add_tab("", {}); };
    cb.on_open = [this]() { open_from_dialog(); };
    cb.on_palette = [this]() { open_palette(); };
    cb.on_format = [this](int format) {
        apply_format(static_cast<ui::CustomMenu::Format>(format));
    };
    cb.on_toggle_serif = [this]() { toggle_serif(); };
    cb.on_command = [this](int id) { menu_command(id); };
    cb.on_clear_recent = [this]() {
        recent_files_.clear();
        (void)recent_files_.save(storage_.recent_file());
        custom_menu_.update_recent_menu(recent_files_.paths());
    };
    cb.on_reading_mode = [this]() { set_reading_mode(!reading_mode_); };
    cb.on_save = [this]() { save_file(); };
    cb.on_save_as = [this]() { save_file_as(); };
    cb.on_export = [this](const std::string& format) { export_as(format); };
    cb.on_print = [this]() { print_document(); };
    cb.on_quit = [this]() { request_quit(); };
    cb.on_copy = [this]() { copy(); };
    cb.on_cut = [this]() { cut(); };
    cb.on_paste = [this]() { paste(); };
    cb.on_undo = [this]() { undo(); };
    cb.on_redo = [this]() { redo(); };
    cb.on_toggle_view = [this]() { toggle_view(); };
    cb.on_zoom = [this](int direction) {
        set_zoom(direction == 0 ? 1.0F : direction > 0 ? zoom_ * 1.1F : zoom_ / 1.1F);
    };
    cb.on_toggle_remote_images = [this]() {
        auto& store = render::ImageStore::instance();
        store.set_remote_enabled(!store.remote_enabled());
        relayout();
    };
    cb.on_theme = [this] { cycle_theme(); };
    cb.on_config = [this] { open_config(); };
    cb.on_outline = [this] { show_panel(ui::OutlinePanel::Section::Outline); };
    cb.on_files = [this] { show_panel(ui::OutlinePanel::Section::Files); };
    cb.on_navigate = [this](int direction) { navigate(direction); };
    cb.on_find = [this](bool replace) { open_find(replace); };
    cb.on_about = [this]() {
        ask(tr("Acerca de vellum"),
            std::string("vellum " VELLUM_VERSION "\n") +
                tr("Visor y editor de Markdown nativo, dibujado por GPU.\nSkia, SDL3 y md4c."),
            {{0, tr("Cerrar")}}, 0);
    };
    cb.on_open_recent = [this](size_t index) {
        if (index < recent_files_.paths().size()) {
            // A copy: opening reorders the recent files list.
            const std::string path = recent_files_.paths()[index];
            open_file_as_tab(path);
        }
    };

    custom_menu_.set_callbacks(std::move(cb));
    custom_menu_.update_recent_menu(recent_files_.paths());
}

}  // namespace vellum::app
