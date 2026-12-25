// SPDX-License-Identifier: MIT
// Session and tab handling: remember, reorder, reopen and their menu.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>

#include "app/application.h"
#include "app/links.h"
#include "editor/table.h"
#include "i18n/i18n.h"
#include "platform/clipboard.h"

namespace vellum::app {

namespace {

// Actions of the right-click menus: tab and document.
enum MenuAction {
    kClose = 1,
    kCloseOthers,
    kCopyPath,
    kOpenFolder,
    kReopen,
    kCut,
    kCopy,
    kPaste,
    kSelectAll,
    kFind,
    kToggleView,
    kUndo,
    kRedo,
    kFormat = 40,       // + CustomMenu::Format
    kTableAction = 60,  // + editor::TableOp
    kSpellAction = 80   // + suggestion; then add and ignore
};

constexpr float kDragThreshold = 8.0F;
constexpr size_t kMaxClosed = 20;

}  // namespace

// ─── Session ─────────────────────────────────────────────────────

void Application::load_session() {
    std::string error;
    if (const auto text = read_text(storage_.session_file().string(), error)) {
        session_ = Session::parse(*text);
    }
    outline_open_ = session_.outline;
    split_ = session_.split;
    focus_mode_ = session_.focus;
    typewriter_ = session_.typewriter;
    live_editing_ = session_.live_editing;
    document_renderer_.set_live(live_editing_);
    document_renderer_.set_focus(focus_mode_);
    chrome_.set_split(split_);
    outline_.set_section(session_.files_panel ? ui::OutlinePanel::Section::Files
                                              : ui::OutlinePanel::Section::Outline);
    window_.place(session_.width, session_.height);
    // Scripts set the size they need, and their pictures must not depend on the screen.
    if (session_.maximized && std::getenv("VELLUM_SCRIPT") == nullptr) {
        window_.maximize();
    }
}

void Application::restore_tabs() {
    size_t active = 0;
    for (size_t i = 0; i < session_.tabs.size(); ++i) {
        const Session::Tab& saved = session_.tabs[i];
        std::string error;
        std::optional<std::string> content = read_text(saved.path, error);
        if (!content) {
            notify(tr("No se pudo reabrir ") + saved.path + ": " + tr(error));
            continue;
        }
        add_tab(std::move(*content), saved.path, render::ScrollAnchor{saved.block, saved.fraction},
                false);
        if (i <= session_.active) {
            active = tabs_.size() - 1;
        }
    }
    if (!tabs_.empty()) {
        activate_tab(active);
    }
}

Session::Tab Application::position_of(const DocumentTab& tab) {
    const render::ScrollAnchor anchor = tab.pending_anchor.value_or(tab.reading);
    return {tab.file_path, anchor.block, anchor.fraction};
}

void Application::save_session() {
    // Opened with specific files, the saved tabs belong to another instance: read
    // them again so as not to undo what it saved meanwhile.
    if (!remember_tabs_) {
        std::string error;
        if (const auto text = read_text(storage_.session_file().string(), error)) {
            const Session saved = Session::parse(*text);
            session_.tabs = saved.tabs;
            session_.active = saved.active;
        }
    }
    // Opened with specific files: the tab session is not overwritten.
    if (remember_tabs_) {
        session_.tabs.clear();
        session_.active = 0;
        for (size_t i = 0; i < tabs_.size(); ++i) {
            if (tabs_[i].file_path.empty()) {
                continue;
            }
            if (i == active_tab_index_) {
                session_.active = session_.tabs.size();
            }
            session_.tabs.push_back(position_of(tabs_[i]));
        }
    }
    // The size remembered is the one of the normal window, to go back to it.
    const SDL_WindowFlags window = SDL_GetWindowFlags(window_.native_handle());
    if ((window & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_FULLSCREEN)) == 0) {
        session_.maximized = (window & SDL_WINDOW_MAXIMIZED) != 0;
        if (!session_.maximized) {
            SDL_GetWindowSize(window_.native_handle(), &session_.width, &session_.height);
        }
    }
    session_.zoom = zoom_;
    session_.outline = outline_open_;
    session_.split = split_;
    session_.focus = focus_mode_;
    session_.typewriter = typewriter_;
    session_.live_editing = live_editing_;
    session_.files_panel = outline_.section() == ui::OutlinePanel::Section::Files;
    std::string text = session_.serialize();
    if (text == saved_session_) {
        return;
    }
    std::error_code ignored;
    std::filesystem::create_directories(storage_.state, ignored);
    if (write_atomic(storage_.session_file().string(), text, true).empty()) {
        saved_session_ = std::move(text);
    }
}

// ─── Tabs ────────────────────────────────────────────────────────

void Application::remember_closed(const DocumentTab& tab) {
    if (tab.file_path.empty()) {
        return;
    }
    closed_.push_back(position_of(tab));
    if (closed_.size() > kMaxClosed) {
        closed_.erase(closed_.begin());
    }
}

void Application::reopen_closed() {
    while (!closed_.empty()) {
        const Session::Tab closed = closed_.back();
        closed_.pop_back();
        if (std::filesystem::is_regular_file(closed.path)) {
            open_file_as_tab(closed.path);
            if (active_tab().file_path == closed.path) {
                active_tab().pending_anchor = render::ScrollAnchor{closed.block, closed.fraction};
                relayout();
            }
            return;
        }
    }
    notify(tr("No hay pestañas cerradas que reabrir"));
}

void Application::close_other_tabs(uint64_t keep) {
    for (size_t i = tabs_.size(); i-- > 0;) {
        if (i < tabs_.size() && tabs_[i].id != keep) {
            const size_t before = tabs_.size();
            close_tab(i);
            if (tabs_.size() == before) {
                return;  // cancelled
            }
        }
    }
}

// Dragging a tab: it changes place on passing half of its neighbour.
void Application::drag_tab(float x) {
    if (!dragged_tab_ || tabs_moved_ || std::abs(x - tab_press_x_) < kDragThreshold) {
        return;
    }
    const size_t from = *dragged_tab_;
    const auto hit = chrome_.hit_test_tabs(x, ui::kMenubarHeight + (ui::kTabBarHeight / 2.0F));
    const size_t to = hit.index;
    const auto span = chrome_.tab_span(to);
    if (to >= tabs_.size() || from >= tabs_.size() || to == from || !span) {
        return;
    }
    const float middle = span->x + (span->width / 2.0F);
    if ((to > from && x < middle) || (to < from && x > middle)) {
        return;
    }
    const auto at = [this](size_t i) { return tabs_.begin() + static_cast<ptrdiff_t>(i); };
    if (from < to) {
        std::rotate(at(from), at(from + 1), at(to + 1));
    } else {
        std::rotate(at(to), at(from), at(from + 1));
    }
    dragged_tab_ = to;
    active_tab_index_ = to;
    tabs_moved_ = true;  // until the redraw, the geometry is the previous one
    needs_redraw_ = true;
}

void Application::open_tab_menu(size_t index, float x, float y) {
    const DocumentTab& tab = tabs_[index];
    const bool has_path = !tab.file_path.empty();
    menu_tab_ = tab.id;
    context_menu_.open(x, y,
                       {{kClose, tr("Cerrar")},
                        {kCloseOthers, tr("Cerrar las demás"), tabs_.size() > 1},
                        {kCopyPath, tr("Copiar ruta"), has_path},
                        {kOpenFolder, tr("Abrir carpeta"), has_path},
                        {kReopen, tr("Reabrir cerrada  (Ctrl+Shift+T)"), !closed_.empty()}},
                       static_cast<float>(gpu_context_.width()),
                       static_cast<float>(gpu_context_.height()));
    needs_redraw_ = true;
}

// Right click on the document.
void Application::open_document_menu(float x, float y) {
    const render::ContentViewport vp = compute_viewport();
    if (x < vp.x || x >= vp.x + vp.width || y < vp.y || y >= vp.y + vp.height) {
        return;
    }
    const bool edit = chrome_.view_mode() == ui::ViewMode::Edit;
    DocumentTab& tab = active_tab();
    if (edit) {
        // As in any editor: outside the selection, the cursor goes to the click.
        const size_t at =
            document_renderer_.edit_position_at(theme_, content_width(), tab.text_buffer.content(),
                                                x - vp.x, y - vp.y + tab.scroll_offset);
        const size_t from = std::min(tab.cursor.position, tab.cursor.selection_anchor);
        const size_t to = std::max(tab.cursor.position, tab.cursor.selection_anchor);
        if (at < from || at > to || from == to) {
            tab.move_cursor(at, false);
        }
    }
    const bool selected =
        edit ? tab.cursor.position != tab.cursor.selection_anchor : selection_.active;
    using Item = ui::ContextMenu::Item;
    std::vector<Item> items;
    suggestions_.clear();
    if (const auto word = edit ? misspelled_at_cursor() : std::nullopt) {
        suggestions_ = speller_.suggest(
            tab.text_buffer.content().substr(word->start, word->end - word->start));
        int id = kSpellAction;
        for (const std::string& suggestion : suggestions_) {
            items.push_back({id++, suggestion});
        }
        items.push_back({id++, tr("Añadir al diccionario")});
        items.push_back({id, tr("Ignorar")});
        items.push_back(ui::ContextMenu::line());
    }
    if (edit) {
        items.push_back({kUndo, tr("Deshacer"), true, "Ctrl+Z"});
        items.push_back({kRedo, tr("Rehacer"), true, "Ctrl+Y"});
        items.push_back(ui::ContextMenu::line());
        items.push_back({kCut, tr("Cortar"), selected, "Ctrl+X"});
    }
    items.push_back({kCopy, tr("Copiar"), selected, "Ctrl+C"});
    if (edit) {
        items.push_back({kPaste, tr("Pegar"), true, "Ctrl+V"});
    }
    items.push_back({kSelectAll, tr("Seleccionar todo"), true, "Ctrl+A"});
    items.push_back(ui::ContextMenu::line());
    if (edit) {
        if (editor::in_table(tab.text_buffer.content(), tab.cursor.position)) {
            using Op = editor::TableOp;
            const auto table = [&](Op op, const char* label) {
                items.push_back({kTableAction + static_cast<int>(op), label});
            };
            table(Op::Format, tr("Ordenar columnas"));
            table(Op::RowBelow, tr("Fila debajo"));
            table(Op::DeleteRow, tr("Eliminar fila"));
            table(Op::ColumnRight, tr("Columna a la derecha"));
            table(Op::DeleteColumn, tr("Eliminar columna"));
            table(Op::AlignLeft, tr("Alinear a la izquierda"));
            table(Op::AlignCenter, tr("Centrar"));
            table(Op::AlignRight, tr("Alinear a la derecha"));
        } else {
            using Format = ui::CustomMenu::Format;
            const auto format = [&](Format which, const char* label, const char* shortcut = "") {
                items.push_back({kFormat + static_cast<int>(which), label, true, shortcut});
            };
            format(Format::Bold, tr("Negrita"), "Ctrl+B");
            format(Format::Italic, tr("Cursiva"), "Ctrl+I");
            format(Format::Code, tr("Código"));
            format(Format::Link, tr("Enlace"), "Ctrl+Shift+L");
            items.push_back(ui::ContextMenu::line());
            format(Format::Heading, tr("Encabezado"));
            format(Format::Bullet, tr("Lista"));
            format(Format::Numbered, tr("Lista numerada"));
            format(Format::Task, tr("Casilla de tarea"));
            format(Format::Quote, tr("Cita"));
        }
        items.push_back(ui::ContextMenu::line());
    }
    items.push_back({kFind, tr("Buscar…"), true, "Ctrl+F"});
    items.push_back({kToggleView, edit ? tr("Ver el documento") : tr("Editar"), true, "Ctrl+E"});
    context_menu_.open(x, y, std::move(items), static_cast<float>(gpu_context_.width()),
                       static_cast<float>(gpu_context_.height()));
    needs_redraw_ = true;
}

void Application::run_tab_action(int action) {
    // The document ones do not depend on any tab.
    switch (action) {
        case kUndo:
            undo();
            return;
        case kRedo:
            redo();
            return;
        case kCut:
            cut();
            return;
        case kCopy:
            copy();
            return;
        case kPaste:
            paste();
            return;
        case kSelectAll:
            select_all();
            return;
        case kFind:
            open_find(false);
            return;
        case kToggleView:
            toggle_view();
            return;
        default:
            break;
    }
    if (action >= kSpellAction) {
        spell_action(action - kSpellAction);
        return;
    }
    if (action >= kTableAction) {
        edit_table(static_cast<editor::TableOp>(action - kTableAction));
        return;
    }
    if (action >= kFormat) {
        apply_format(static_cast<ui::CustomMenu::Format>(action - kFormat));
        return;
    }
    const auto found = std::ranges::find(tabs_, menu_tab_, &DocumentTab::id);
    if (found == tabs_.end()) {
        return;
    }
    const auto index = static_cast<size_t>(found - tabs_.begin());
    const std::string path = found->file_path;
    switch (action) {
        case kClose:
            close_tab(index);
            break;
        case kCloseOthers:
            activate_tab(index);
            close_other_tabs(menu_tab_);
            break;
        case kCopyPath:
            platform::Clipboard::set_text(path);
            notify(tr("Ruta copiada"));
            break;
        case kOpenFolder:
            open_external(file_url(std::filesystem::path(path).parent_path().string()));
            break;
        case kReopen:
            reopen_closed();
            break;
        default:
            break;
    }
}

}  // namespace vellum::app
