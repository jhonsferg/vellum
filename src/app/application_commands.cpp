// SPDX-License-Identifier: MIT
// Toolbar, command palette and reading mode.
#include <SDL3/SDL.h>

#include "app/application.h"
#include "editor/format.h"
#include "i18n/i18n.h"
#include "render/fonts.h"
#include "render/image_store.h"

namespace vellum::app {

void Application::set_reading_mode(bool on) {
    if (reading_mode_ == on) {
        return;
    }
    reading_mode_ = on;
    custom_menu_.close_dropdown();
    context_menu_.close();
    toolbar_.leave();
    (void)SDL_SetWindowFullscreen(window_.native_handle(), on);
    relayout();
    if (on) {
        notify(tr("Modo lectura · Esc para salir"));
    }
}

void Application::run_tool(ui::Toolbar::Tool tool) {
    using Tool = ui::Toolbar::Tool;
    switch (tool) {
        case Tool::Outline:
            toggle_outline();
            break;
        case Tool::Open:
            open_from_dialog();
            break;
        case Tool::Print:
            print_document();
            break;
        case Tool::Export:
            export_as("pdf");
            break;
        case Tool::Search:
            open_find(false);
            break;
        case Tool::ZoomOut:
            set_zoom(zoom_ / 1.1F);
            break;
        case Tool::ZoomReset:
            set_zoom(1.0F);
            break;
        case Tool::ZoomIn:
            set_zoom(zoom_ * 1.1F);
            break;
        case Tool::Theme:
            cycle_theme();
            break;
        case Tool::FullScreen:
            set_reading_mode(true);
            break;
    }
}

// Bold, lists and so on, on the editor selection.
void Application::apply_format(ui::CustomMenu::Format format) {
    if (chrome_.view_mode() != ui::ViewMode::Edit) {
        notify(tr("El formato se aplica en el modo Editor (Ctrl+E)"));
        return;
    }
    DocumentTab& tab = active_tab();
    const std::string_view text = tab.text_buffer.content();
    const size_t from = std::min(tab.cursor.position, tab.cursor.selection_anchor);
    const size_t to = std::max(tab.cursor.position, tab.cursor.selection_anchor);
    using Format = ui::CustomMenu::Format;
    using editor::LinePrefix;
    editor::FormatEdit edit;
    switch (format) {
        case Format::Bold:
            edit = editor::toggle_wrap(text, from, to, "**");
            break;
        case Format::Italic:
            edit = editor::toggle_wrap(text, from, to, "*");
            break;
        case Format::Code:
            edit = editor::toggle_wrap(text, from, to, "`");
            break;
        case Format::Link:
            edit = editor::make_link(text, from, to);
            break;
        case Format::Heading:
            edit = editor::toggle_prefix(text, from, to, LinePrefix::Heading);
            break;
        case Format::Bullet:
            edit = editor::toggle_prefix(text, from, to, LinePrefix::Bullet);
            break;
        case Format::Numbered:
            edit = editor::toggle_prefix(text, from, to, LinePrefix::Numbered);
            break;
        case Format::Task:
            edit = editor::toggle_prefix(text, from, to, LinePrefix::Task);
            break;
        case Format::Quote:
            edit = editor::toggle_prefix(text, from, to, LinePrefix::Quote);
            break;
    }
    apply_edit(edit);
}

// A single undo step, and the selection the command asks for.
void Application::apply_edit(const editor::FormatEdit& edit) {
    DocumentTab& tab = active_tab();
    if (edit.to > edit.from) {
        tab.replace_range(edit.from, edit.to, edit.text);
    } else {
        tab.move_cursor(edit.from, false);
        tab.insert_text(edit.text);
    }
    tab.move_cursor(edit.anchor, false);
    tab.move_cursor(edit.cursor, true);
    after_edit();
}

void Application::insert_snippet(int id) {
    if (chrome_.view_mode() != ui::ViewMode::Edit) {
        notify(tr("Se inserta en el modo Editor (Ctrl+E)"));
        return;
    }
    const DocumentTab& tab = active_tab();
    const std::string_view text = tab.text_buffer.content();
    const size_t from = tab.cursor.selection_start();
    const size_t to = tab.cursor.selection_end();
    const auto block = [&](const char* before, const char* sample, const char* after) {
        apply_edit(editor::insert_block(text, from, to, before, sample, after));
    };
    using Menu = ui::CustomMenu;
    switch (id) {
        case Menu::kInsertTable:
            block("| ", "Columna 1",
                  " | Columna 2 |\n|-----------|-----------|\n| dato      | dato      |");
            break;
        case Menu::kInsertCode:
            block("```\n", "código", "\n```");
            break;
        case Menu::kInsertFormula:
            block("$$\n", "E = mc^2", "\n$$");
            break;
        case Menu::kInsertDiagram:
            block("```mermaid\nflowchart LR\n    ", "A[Inicio] --> B[Fin]", "\n```");
            break;
        default:
            break;
    }
}

void Application::insert_image() {
    if (chrome_.view_mode() != ui::ViewMode::Edit) {
        notify(tr("Se inserta en el modo Editor (Ctrl+E)"));
        return;
    }
    const std::string chosen =
        choose_file(ui::FileDialog::Mode::Open, tr("Insertar imagen"), {},
                    {".png", ".jpg", ".jpeg", ".gif", ".webp", ".svg", ".bmp"});
    if (!chosen.empty()) {
        insert_image_reference(chosen);
    }
}

// To the previous or next heading from the current place.
void Application::step_heading(int direction) {
    std::vector<ui::OutlinePanel::Entry> headings;
    std::vector<size_t> targets;
    collect_headings(headings, targets);
    const DocumentTab& tab = active_tab();
    const bool edit = chrome_.view_mode() == ui::ViewMode::Edit;
    // Position of a heading and the current one, in the same units.
    const auto at = [&](size_t target) {
        return edit ? static_cast<float>(target)
                    : tab.paragraph_builder.blocks()[target].top - 8.0F;
    };
    const float here = edit ? static_cast<float>(tab.cursor.position) : tab.scroll_offset;
    if (direction > 0) {
        for (const size_t target : targets) {
            if (at(target) > here + 1.0F) {
                jump_to(target);
                return;
            }
        }
    } else {
        for (size_t i = targets.size(); i-- > 0;) {
            if (at(targets[i]) < here - 1.0F) {
                jump_to(targets[i]);
                return;
            }
        }
    }
    notify(direction > 0 ? tr("No hay más encabezados") : tr("No hay encabezados antes"));
}

void Application::show_shortcuts() {
    ask(tr("Atajos de teclado"),
        tr("Ctrl+N nuevo · Ctrl+O abrir · Ctrl+S guardar · Ctrl+Shift+S guardar como\n"
           "Ctrl+W cerrar pestaña · Ctrl+Shift+T reabrir · Ctrl+Q salir\n"
           "Ctrl+Z deshacer · Ctrl+Y rehacer · Ctrl+X, C, V portapapeles\n"
           "Ctrl+F buscar · Ctrl+H reemplazar · Ctrl+A seleccionar todo\n"
           "Ctrl+B negrita · Ctrl+I cursiva · Ctrl+Shift+L enlace\n"
           "Ctrl+E editor o vista · F8 vista dividida · F11 modo lectura · Ctrl+K paleta\n"
           "F7 concentración · F9 máquina de escribir · Ctrl+Shift+F buscar en la carpeta\n"
           "Tab y Shift+Tab en una tabla: celda siguiente y anterior\n"
           "Ctrl+Shift+O índice · Ctrl+Shift+D archivos\n"
           "Ctrl++, Ctrl+-, Ctrl+0 zoom · Ctrl+Tab cambiar de pestaña\n"
           "Ctrl+Shift+E exportar a PDF · Ctrl+P imprimir · Ctrl+, configuración"),
        {{0, tr("Cerrar")}}, 0);
}

void Application::menu_command(int id) {
    using Menu = ui::CustomMenu;
    switch (id) {
        case Menu::kSelectAll:
            select_all();
            break;
        case Menu::kSplit:
            show_mode(split_visible() ? ui::Chrome::Segment::Edit : ui::Chrome::Segment::Split);
            break;
        case Menu::kAutosave:
            toggle_autosave();
            break;
        case Menu::kSpellOff:
            set_spelling("off");
            break;
        case Menu::kLangEs:
            set_interface_language("es");
            break;
        case Menu::kLangEn:
            set_interface_language("en");
            break;
        case Menu::kLangSystem:
            set_interface_language("system");
            break;
        case Menu::kCopyHtml:
            copy_as_html();
            break;
        case Menu::kFolderSearch:
            open_folder_search();
            break;
        case Menu::kFocus:
            toggle_focus_mode();
            break;
        case Menu::kTypewriter:
            toggle_typewriter();
            break;
        case Menu::kLive:
            toggle_live_editing();
            break;
        case Menu::kThemeSystem:
            save_setting("appearance.theme", "system");
            break;
        case Menu::kThemeLight:
            save_setting("appearance.theme", "light");
            break;
        case Menu::kThemeDark:
            save_setting("appearance.theme", "dark");
            break;
        case Menu::kNextTab:
            activate_tab((active_tab_index_ + 1) % tabs_.size());
            break;
        case Menu::kPreviousTab:
            activate_tab((active_tab_index_ + tabs_.size() - 1) % tabs_.size());
            break;
        case Menu::kNextHeading:
            step_heading(1);
            break;
        case Menu::kPreviousHeading:
            step_heading(-1);
            break;
        case Menu::kGoToHeading:
            open_palette(true);
            break;
        case Menu::kShortcuts:
            show_shortcuts();
            break;
        case Menu::kInsertImage:
            insert_image();
            break;
        default:
            if (id >= Menu::kSpellFirst &&
                static_cast<size_t>(id - Menu::kSpellFirst) < dictionaries_.size()) {
                set_spelling(dictionaries_[static_cast<size_t>(id - Menu::kSpellFirst)].code);
            } else if (id >= Menu::kTable && id < Menu::kTable + 10) {
                edit_table(static_cast<editor::TableOp>(id - Menu::kTable));
            } else {
                insert_snippet(id);
            }
            break;
    }
}

void Application::sync_menu() {
    using Menu = ui::CustomMenu;
    const bool edit = chrome_.view_mode() == ui::ViewMode::Edit;
    const auto section = outline_.section();
    custom_menu_.set_checked(Menu::kToggleView, edit);
    custom_menu_.set_checked(Menu::kOutline,
                             outline_open_ && section == ui::OutlinePanel::Section::Outline);
    custom_menu_.set_checked(Menu::kFiles,
                             outline_open_ && section == ui::OutlinePanel::Section::Files);
    custom_menu_.set_checked(Menu::kReading, reading_mode_);
    custom_menu_.set_checked(Menu::kSplit, split_visible());
    custom_menu_.set_checked(Menu::kAutosave, config_.autosave);
    custom_menu_.set_checked(Menu::kFocus, focus_mode_);
    custom_menu_.set_checked(Menu::kLangEs, config_.language == "es");
    custom_menu_.set_checked(Menu::kLangEn, config_.language == "en");
    custom_menu_.set_checked(Menu::kLangSystem, config_.language == "system");
    custom_menu_.set_checked(Menu::kSpellOff, config_.spelling == "off");
    for (size_t i = 0; i < dictionaries_.size(); ++i) {
        custom_menu_.set_checked(Menu::kSpellFirst + static_cast<int>(i),
                                 config_.spelling == dictionaries_[i].code);
    }
    custom_menu_.set_checked(Menu::kTypewriter, typewriter_);
    custom_menu_.set_checked(Menu::kLive, live_editing_);
    const bool table =
        edit && editor::in_table(active_tab().text_buffer.content(), active_tab().cursor.position);
    for (int id = Menu::kTable; id < Menu::kTable + 10; ++id) {
        custom_menu_.set_enabled(id, table);
    }
    custom_menu_.set_checked(Menu::kSerif, config_.font == render::preferred_serif());
    custom_menu_.set_checked(Menu::kRemoteImages, render::ImageStore::instance().remote_enabled());
    custom_menu_.set_checked(Menu::kThemeSystem, config_.theme == ThemeMode::System);
    custom_menu_.set_checked(Menu::kThemeLight, config_.theme == ThemeMode::Light);
    custom_menu_.set_checked(Menu::kThemeDark, config_.theme == ThemeMode::Dark);
    // Formatting and insertion only make sense while writing.
    for (int id = 60; id <= 68; ++id) {
        custom_menu_.set_enabled(id, edit);
    }
    for (int id = Menu::kInsertImage; id <= Menu::kInsertDiagram; ++id) {
        custom_menu_.set_enabled(id, edit);
    }
}

// Switches the document font between the screen one and a serif.
void Application::toggle_serif() {
    const std::string& serif = render::preferred_serif();
    const bool on = config_.font != serif;
    save_setting("appearance.font", on ? serif : std::string("sans-serif"));
}

void Application::open_palette(bool headings_only) {
    std::vector<ui::CommandPalette::Entry> entries;
    palette_actions_.clear();
    const auto add = [&](std::string title, std::string hint, std::function<void()> action) {
        entries.push_back({std::move(title), std::move(hint)});
        palette_actions_.push_back(std::move(action));
    };
    searching_folder_ = false;
    sync_menu();
    const auto commands =
        headings_only ? std::vector<ui::CustomMenu::Command>() : custom_menu_.commands();
    for (const ui::CustomMenu::Command& command : commands) {
        add(command.title, command.shortcut,
            [this, id = command.id] { custom_menu_.activate(id); });
    }
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (!headings_only && i != active_tab_index_) {
            add(tabs_[i].display_name(), tr("Pestaña"), [this, id = tabs_[i].id] {
                for (size_t at = 0; at < tabs_.size(); ++at) {
                    if (tabs_[at].id == id) {
                        activate_tab(at);
                        return;
                    }
                }
            });
        }
    }
    std::vector<ui::OutlinePanel::Entry> headings;
    std::vector<size_t> targets;
    collect_headings(headings, targets);
    for (size_t i = 0; i < headings.size(); ++i) {
        add(headings[i].title, tr("Encabezado"), [this, target = targets[i]] { jump_to(target); });
    }
    custom_menu_.close_dropdown();
    context_menu_.close();
    toolbar_.leave();
    palette_.open(std::move(entries));
    needs_redraw_ = true;
}

void Application::run_palette(size_t index) {
    if (searching_folder_) {
        // The searched text stays in the palette while the result is opened.
        palette_.close();
        searching_folder_ = false;
        open_search_hit(index);
        return;
    }
    palette_.close();
    if (index < palette_actions_.size()) {
        // The command may reopen the palette and rebuild the list.
        const auto action = palette_actions_[index];
        action();
    }
}

// While the palette is open, keyboard and mouse belong to it.
bool Application::palette_event(const platform::InputEvent& event) {
    if (!palette_.visible()) {
        return false;
    }
    using platform::InputEventType;
    switch (event.type) {
        case InputEventType::TextInput:
            palette_.type(event.text);
            if (searching_folder_) {
                update_folder_search();
            }
            return true;
        case InputEventType::KeyDown:
            switch (static_cast<SDL_Keycode>(event.key_code)) {
                case SDLK_ESCAPE:
                    palette_.close();
                    break;
                case SDLK_UP:
                    palette_.move(-1);
                    break;
                case SDLK_DOWN:
                    palette_.move(1);
                    break;
                case SDLK_BACKSPACE:
                    palette_.backspace();
                    if (searching_folder_) {
                        update_folder_search();
                    }
                    break;
                case SDLK_RETURN:
                case SDLK_KP_ENTER:
                    if (const auto index = palette_.selected()) {
                        run_palette(*index);
                    }
                    break;
                case SDLK_K:
                    if (event.ctrl) {
                        palette_.close();
                    }
                    break;
                default:
                    break;
            }
            return true;
        case InputEventType::MouseMove:
            (void)palette_.hover(event.mouse_x, event.mouse_y);
            return true;
        case InputEventType::MouseButtonDown:
            if (const auto index = palette_.hit(event.mouse_x, event.mouse_y)) {
                run_palette(*index);
            } else if (!palette_.contains(event.mouse_x, event.mouse_y)) {
                palette_.close();
            }
            return true;
        case InputEventType::MouseWheel:
            palette_.move(event.scroll_y > 0.0F ? -1 : 1);
            return true;
        default:
            return false;
    }
}

}  // namespace vellum::app
