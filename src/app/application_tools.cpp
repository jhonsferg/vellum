// SPDX-License-Identifier: MIT
// Tables, copy as HTML, folder search and writing modes.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <filesystem>

#include "app/application.h"
#include "editor/preprocess.h"
#include "editor/table.h"
#include "i18n/i18n.h"
#include "platform/clipboard.h"
#include "platform/sdl_ptr.h"
#include "render/bundled_fonts.h"
#include "render/export/html.h"
#include "render/image_store.h"

namespace vellum::app {

namespace fs = std::filesystem;

void Application::edit_table(editor::TableOp op) {
    if (chrome_.view_mode() != ui::ViewMode::Edit) {
        notify(tr("Las tablas se editan en el modo Editor (Ctrl+E)"));
        return;
    }
    const DocumentTab& tab = active_tab();
    const auto edit = editor::table_edit(tab.text_buffer.content(), tab.cursor.position, op);
    if (!edit) {
        notify(tr("El cursor no está en una tabla"));
        return;
    }
    const std::string_view current =
        tab.text_buffer.content().substr(edit->from, edit->to - edit->from);
    // If only the cursor moves there is nothing to undo.
    if (current == edit->text) {
        active_tab().move_cursor(edit->anchor, false);
        active_tab().move_cursor(edit->cursor, true);
        reveal_caret();
        return;
    }
    apply_edit(*edit);
}

// The editor selection, or the whole document, as HTML on the clipboard.
void Application::copy_as_html() {
    DocumentTab& tab = active_tab();
    const bool edit = chrome_.view_mode() == ui::ViewMode::Edit;
    const std::string source = edit && tab.cursor.has_selection()
                                   ? tab.selection_text()
                                   : std::string(tab.text_buffer.content());
    const auto page =
        render::export_html(editor::preprocess(source), base_dir(tab), tab.display_name(),
                            render::ImageStore::instance().remote_enabled());
    if (!page) {
        notify(tr("No se pudo convertir a HTML"));
        return;
    }
    // Content only: the page and its styles are for exporting.
    constexpr std::string_view kOpen = "<main>\n";
    const size_t from = page->find(kOpen);
    const size_t to = page->rfind("</main>");
    const std::string body = from == std::string::npos || to == std::string::npos
                                 ? *page
                                 : page->substr(from + kOpen.size(), to - from - kOpen.size());
    platform::Clipboard::set_text(body);
    notify(tr("Copiado como HTML"));
}

// Documents of the current folder that contain the typed text.
void Application::open_folder_search() {
    const std::string folder = base_dir(active_tab());
    if (folder.empty()) {
        notify(tr("Guarda el documento para buscar en su carpeta"));
        return;
    }
    folder_index_ = {};
    folder_root_ = folder;
    folder_hits_.clear();
    custom_menu_.close_dropdown();
    context_menu_.close();
    toolbar_.leave();
    palette_.open_search(tr("Leyendo la carpeta…"));
    searching_folder_ = true;
    folder_loading_ = true;
    needs_redraw_ = true;
    // Reading a large folder takes time: typing is possible meanwhile.
    worker_->post([this, folder, id = ++folder_search_id_]() -> Worker::Done {
        auto index = std::make_shared<editor::FolderIndex>();
        index->load(folder);
        return [this, index, id] {
            if (id != folder_search_id_) {
                return;
            }
            folder_index_ = std::move(*index);
            folder_loading_ = false;
            if (searching_folder_ && palette_.visible()) {
                palette_.set_placeholder(tr("Buscar en ") + folder_root_.filename().string() + "…");
                update_folder_search();
            }
            needs_redraw_ = true;
        };
    });
}

void Application::update_folder_search() {
    folder_hits_ = folder_index_.search(palette_.query());
    std::vector<ui::CommandPalette::Entry> entries;
    for (const auto& hit : folder_hits_) {
        std::error_code error;
        const std::string name = fs::relative(hit.path, folder_root_, error).generic_string();
        entries.push_back({hit.snippet, name + ":" + std::to_string(hit.line)});
    }
    palette_.set_results(std::move(entries));
}

void Application::open_search_hit(size_t index) {
    if (index >= folder_hits_.size()) {
        return;
    }
    const auto hit = folder_hits_[index];
    const std::string query(palette_.query());
    open_file_as_tab(hit.path.string());
    if (active_tab().file_path != fs::absolute(hit.path).string()) {
        return;
    }
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        DocumentTab& tab = active_tab();
        // The tab may have changes: search in what is on screen.
        const auto found = editor::find_all(tab.text_buffer.content(), query, hit.ordinal + 1);
        if (!found.empty()) {
            tab.move_cursor(found.back().start, false);
            tab.move_cursor(found.back().end, true);
            reveal_caret();
        }
        return;
    }
    find_bar_.set_query(query);
    open_find(false);
    for (size_t i = 0; i < hit.ordinal && i + 1 < match_count(); ++i) {
        step_match(1);
    }
}

void Application::toggle_focus_mode() {
    focus_mode_ = !focus_mode_;
    document_renderer_.set_focus(focus_mode_);
    notify(focus_mode_ ? tr("Concentración: solo se destaca el párrafo en curso (editor)")
                       : tr("Concentración desactivada"));
}

void Application::toggle_typewriter() {
    typewriter_ = !typewriter_;
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        reveal_caret();
        relayout();
        reveal_caret();
    }
    notify(typewriter_ ? tr("Máquina de escribir: la línea en curso queda centrada (editor)")
                       : tr("Máquina de escribir desactivada"));
}

void Application::toggle_live_editing() {
    live_editing_ = !live_editing_;
    document_renderer_.set_live(live_editing_);
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        relayout();
        reveal_caret();
    }
    notify(live_editing_
               ? tr("Edición en vivo: las marcas se ven solo en la línea del cursor (editor)")
               : tr("Edición en vivo desactivada"));
}

// Those shipped with vellum and those added by the user.
void Application::find_spelling_dictionaries() {
    dictionaries_ =
        editor::find_dictionaries({render::bundled_fonts_folder().parent_path() / "dictionaries",
                                   storage_.config / "dictionaries"});
    // By name; a leading accent does not send it to the end of the list.
    const auto key = [this](const editor::Dictionary& dictionary) {
        std::string name = dictionary_name(dictionary.code);
        if (name.starts_with("\xC3\x81")) {
            name.replace(0, 2, "A");
        }
        return name;
    };
    std::ranges::sort(dictionaries_, {}, key);
    std::vector<std::string> names;
    for (const auto& dictionary : dictionaries_) {
        names.push_back(dictionary_name(dictionary.code));
    }
    custom_menu_.set_dictionaries(std::move(names));
    custom_menu_.update_recent_menu(recent_files_.paths());
}

std::string Application::dictionary_name(const std::string& code) const {
    struct Name {
        const char* code;
        const char* spanish;
        const char* english;
    };
    static constexpr Name kNames[] = {
        {"ar", "Árabe", "Arabic"},     {"bn", "Bengalí", "Bengali"},
        {"de", "Alemán", "German"},    {"en", "Inglés", "English"},
        {"es", "Español", "Spanish"},  {"fr", "Francés", "French"},
        {"hi", "Hindi", "Hindi"},      {"id", "Indonesio", "Indonesian"},
        {"it", "Italiano", "Italian"}, {"pt", "Portugués", "Portuguese"},
        {"ru", "Ruso", "Russian"}};
    for (const Name& name : kNames) {
        if (code == name.code) {
            return language() == Language::English ? name.english : name.spanish;
        }
    }
    return code;
}

// Loads (or drops) the dictionary the configuration asks for. Large ones take
// time, so they are read in the background.
void Application::apply_spelling() {
    const auto marks = [this] {
        if (speller_.active()) {
            document_renderer_.set_speller(
                [this](std::string_view line) { return speller_.misspelled(line); });
        } else {
            document_renderer_.set_speller({});
        }
        needs_redraw_ = true;
    };
    if (config_.spelling == spelling_loaded_) {
        return;
    }
    spelling_loaded_ = config_.spelling;
    const auto found =
        std::ranges::find(dictionaries_, config_.spelling, &editor::Dictionary::code);
    if (found == dictionaries_.end()) {
        if (config_.spelling != "off") {
            notify(tr("No se encontró el diccionario"));
        }
        speller_ = editor::SpellChecker();
        marks();
        return;
    }
    worker_->post([this, marks, dictionary = *found,
                   personal = storage_.dictionary_file()]() -> Worker::Done {
        auto loaded = std::make_shared<editor::SpellChecker>();
        loaded->load(dictionary, personal);
        return [this, marks, loaded, code = dictionary.code] {
            if (code != spelling_loaded_) {
                return;  // another one was chosen meanwhile
            }
            speller_ = std::move(*loaded);
            if (!speller_.active()) {
                notify(tr("No se encontró el diccionario"));
            }
            marks();
        };
    });
}

void Application::set_spelling(const std::string& code) {
    if (save_setting("editor.spelling", code)) {
        notify(code == "off" ? std::string(tr("Corrector desactivado"))
                             : tr("Corrector: ") + dictionary_name(code));
    }
}

std::optional<editor::Range> Application::misspelled_at_cursor() {
    const DocumentTab& tab = active_tab();
    return document_renderer_.marked_at(tab.text_buffer.content(), tab.cursor.position);
}

// Context menu options: 0..4 suggestions, then add and ignore.
void Application::spell_action(int which) {
    const auto word = misspelled_at_cursor();
    if (!word) {
        return;
    }
    const std::string text(
        active_tab().text_buffer.content().substr(word->start, word->end - word->start));
    if (which < static_cast<int>(suggestions_.size())) {
        const std::string& with = suggestions_[static_cast<size_t>(which)];
        const size_t end = word->start + with.size();
        apply_edit({word->start, word->end, with, end, end});
        return;
    }
    if (which == static_cast<int>(suggestions_.size())) {
        notify(speller_.add(text) ? tr("Añadida a tu diccionario")
                                  : tr("No se pudo guardar la palabra"));
    } else {
        speller_.ignore(text);
    }
    needs_redraw_ = true;
}

// Interface language: the chosen one or, with "system", that of the session.
Language Application::configured_language() const {
    bool english = config_.language == "en";
    if (config_.language == "system") {
        int count = 0;
        const platform::SdlPtr<SDL_Locale*> locales(SDL_GetPreferredLocales(&count));
        english =
            locales != nullptr && count > 0 && std::strcmp(locales.get()[0]->language, "es") != 0;
    }
    return english ? Language::English : Language::Spanish;
}

void Application::apply_language() {
    const Language wanted = configured_language();
    if (wanted == language()) {
        return;
    }
    set_language(wanted);
    find_spelling_dictionaries();  // rebuilds the menus with translated names
    context_menu_.close();
    needs_redraw_ = true;
}

void Application::set_interface_language(const std::string& language) {
    (void)save_setting("general.language", language);
}

}  // namespace vellum::app
