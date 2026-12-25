// SPDX-License-Identifier: MIT
// Everything that protects the user's work: saving, changes made by other
// programs and recovery copies.
#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <utility>

#include "app/application.h"
#include "app/script.h"
#include "i18n/i18n.h"
#include "platform/clipboard.h"
#include "platform/paths.h"

namespace vellum::app {

namespace {

constexpr uint64_t kSnapshotMs = 2000;
constexpr uint64_t kNoticeMs = 6000;

std::string file_name(const DocumentTab& tab) {
    return tab.file_path.empty() ? std::string(tr("Sin título"))
                                 : std::filesystem::path(tab.file_path).filename().string();
}

}  // namespace

// Waits for the open dialog to be answered without ceasing to paint.
void Application::wait_dialog() {
    custom_menu_.close_dropdown();
    context_menu_.close();
    palette_.close();
    selecting_ = false;
    dragging_thumb_ = false;
    dragged_tab_.reset();
    const bool nested = in_dialog_;
    in_dialog_ = true;
    needs_redraw_ = true;
#ifdef VELLUM_ENABLE_SCRIPTING
    int idle = 0;
#endif
    while (running_ && !message_result_ && !file_result_) {
        tick();
#ifdef VELLUM_ENABLE_SCRIPTING
        // Script exhausted: nobody is there to answer.
        if (script_ && !script_->active() && std::getenv("VELLUM_SCRIPT") != nullptr &&
            ++idle > 20) {
            break;
        }
#endif
    }
    in_dialog_ = nested;
    needs_redraw_ = true;
}

void Application::modal_event(const platform::InputEvent& event) {
    using platform::InputEventType;
    switch (event.type) {
        case InputEventType::WindowResized:
            resize_pending_ = true;
            resize_width_ = event.width;
            resize_height_ = event.height;
            return;
        case InputEventType::Quit:  // closing the window cancels the dialog
            if (file_dialog_) {
                file_result_ = std::string();
            }
            if (message_dialog_) {
                platform::InputEvent escape;
                escape.type = InputEventType::KeyDown;
                escape.key_code = SDLK_ESCAPE;
                message_result_ = message_dialog_->handle(escape, 0.0F, 0.0F);
            }
            return;
        default:
            break;
    }
    const auto width = static_cast<float>(gpu_context_.width());
    const auto height = static_cast<float>(gpu_context_.height());
    platform::InputEvent input = event;
    if (file_dialog_) {
        if (event.type == InputEventType::KeyDown && event.ctrl && event.key_code == SDLK_V) {
            input.type = InputEventType::TextInput;
            input.text = platform::Clipboard::get_text();
        }
        if (auto chosen = file_dialog_->handle(input, width, height)) {
            file_result_ = std::move(*chosen);
        }
    } else if (message_dialog_) {
        message_result_ = message_dialog_->handle(input, width, height);
    }
}

int Application::ask(const std::string& title, const std::string& message,
                     std::vector<Choice> choices, int cancel, std::optional<int> preferred) {
#ifdef VELLUM_ENABLE_SCRIPTING
    // Scripts can answer in advance with "answer N" or, for what appears before
    // they run, with VELLUM_ANSWER.
    if (std::getenv("VELLUM_SCRIPT") != nullptr) {
        const char* preset = std::getenv("VELLUM_ANSWER");
        if (scripted_answer_ || preset != nullptr || !script_) {
            const int answer =
                scripted_answer_.value_or(preset != nullptr ? std::atoi(preset) : cancel);
            scripted_answer_.reset();
#ifdef _WIN32
            ::_putenv_s("VELLUM_ANSWER", "");  // valid for one dialog only
#else
            ::unsetenv("VELLUM_ANSWER");  // valid for one dialog only
#endif
            std::printf("diálogo: %s -> %d\n", message.c_str(), answer);
            return answer;
        }
    }
#endif
    message_result_.reset();
    message_dialog_.emplace(theme_, title, message, std::move(choices), cancel,
                            preferred.value_or(cancel));
    wait_dialog();
    const int answer = message_result_.value_or(cancel);
    message_dialog_.reset();
    message_result_.reset();
    std::printf("diálogo: %s -> %d\n", message.c_str(), answer);
    return answer;
}

std::string Application::choose_file(ui::FileDialog::Mode mode, const std::string& title,
                                     const std::string& name, std::vector<std::string> extensions) {
    namespace fs = std::filesystem;
    // Next to the open document; if it has no path, where we were last time.
    std::string folder = base_dir(active_tab());
    if (folder.empty()) {
        folder = dialog_folder_;
    }
    if (folder.empty()) {
        const fs::path home = platform::home_folder();
        folder = home.empty() ? "." : home.string();
    }
    file_result_.reset();
    file_dialog_.emplace(mode, title, fs::path(folder), name, std::move(extensions));
    wait_dialog();
    std::string chosen = file_result_.value_or(std::string());
    dialog_folder_ = file_dialog_->folder().string();
    file_dialog_.reset();
    file_result_.reset();
    return chosen;
}

void Application::notify(std::string text) {
    std::printf("aviso: %s\n", text.c_str());
    notice_ = std::move(text);
    notice_fade_.start();
    notice_until_ms_ = SDL_GetTicks() + kNoticeMs;
    needs_redraw_ = true;
}

// Replaces the visible tab with what is on disk without losing the place.
bool Application::reload_active() {
    DocumentTab& tab = active_tab();
    const auto anchor = render::capture_anchor(tab.paragraph_builder.blocks(), tab.scroll_offset);
    std::string error;
    if (!tab.reload(&error)) {
        notify(tr("No se pudo recargar ") + file_name(tab) + ": " + tr(error));
        return false;
    }
    if (chrome_.view_mode() == ui::ViewMode::Preview && !tab.paragraph_builder.valid()) {
        tab.pending_anchor = anchor;
    }
    selection_ = {};
    selecting_ = false;
    relayout();
    return true;
}

// Only the visible tab: the others are checked when activated.
void Application::check_external_changes() {
    if (in_dialog_ || tabs_.empty()) {
        return;
    }
    DocumentTab& tab = active_tab();
    switch (tab.check_disk()) {
        case DiskState::Changed:
            if (!tab.dirty) {
                if (reload_active()) {
                    notify(file_name(tab) + tr(" cambió en disco y se ha recargado"));
                }
            } else {
                // Marked before asking, so as not to repeat the question.
                tab.ignore_disk_version();
                const int choice =
                    ask(tr("El archivo cambió en disco"),
                        "\"" + file_name(tab) +
                            tr("\" cambió en disco y aquí tiene cambios sin guardar."),
                        {{0, tr("Conservar los míos")}, {1, tr("Recargar y perder los míos")}}, 0);
                if (choice == 1) {
                    reload_active();
                }
            }
            break;
        case DiskState::Deleted:
            tab.mark_missing();
            notify(file_name(tab) + tr(" ya no existe en disco; guarda para crearlo de nuevo"));
            break;
        case DiskState::Unreadable:
            tab.ignore_disk_version();
            notify(file_name(tab) + tr(" cambió en disco y ahora no se puede leer"));
            break;
        case DiskState::Unchanged:
            break;
    }
}

void Application::save_file() {
    DocumentTab& tab = active_tab();
    if (tab.file_path.empty()) {
        save_file_as();
        return;
    }
    if (tab.check_disk(true) == DiskState::Changed) {
        const int choice = ask(tr("El archivo cambió en disco"),
                               "\"" + file_name(tab) + tr("\" cambió en disco desde que se abrió."),
                               {{0, tr("Cancelar")},
                                {1, tr("Recargar")},
                                {2, tr("Guardar como…")},
                                {3, tr("Sobrescribir")}},
                               0);
        if (choice == 1) {
            reload_active();
        } else if (choice == 2) {
            save_file_as();
        }
        if (choice != 3) {
            return;
        }
    }
    write_active();
}

void Application::save_file_as() {
    std::string path;
#ifdef VELLUM_ENABLE_SCRIPTING
    path = std::exchange(scripted_path_, {});
#endif
    if (path.empty()) {
        const DocumentTab& current = active_tab();
        const std::string name = current.file_path.empty()
                                     ? std::string("documento.md")
                                     : std::filesystem::path(current.file_path).filename().string();
        path =
            choose_file(ui::FileDialog::Mode::Save, tr("Guardar como"), name, {".md", ".markdown"});
    }
    if (path.empty()) {
        return;
    }
    DocumentTab& tab = active_tab();
    const std::string previous = tab.file_path;
    const FileStamp stamp = tab.stamp;
    tab.file_path = std::filesystem::absolute(path).string();
    // The dialog already asked for permission to replace: do not compare with disk.
    if (!write_active()) {
        tab.file_path = previous;
        tab.stamp = stamp;
    }
}

bool Application::write_active() {
    DocumentTab& tab = active_tab();
    std::string error;
    if (!tab.save(&error)) {
        const std::string message = tr("No se pudo guardar ") + tab.file_path + ": " + tr(error);
        std::fprintf(stderr, "vellum: %s\n", message.c_str());
        ask(tr("No se pudo guardar"), message, {{0, tr("Aceptar")}}, 0);
        return false;
    }
    forget_snapshot(tab);
    if (active_tab().file_path == config_path()) {
        load_config();
    }
    recent_files_.add(tab.file_path);
    (void)recent_files_.save(storage_.recent_file());
    custom_menu_.update_recent_menu(recent_files_.paths());
    needs_redraw_ = true;
    return true;
}

// ─── Recovery ────────────────────────────────────────────────────

void Application::forget_snapshot(DocumentTab& tab) {
    recovery_->remove(tab.id);
    tab.snapshot_hash = 0;
}

void Application::snapshot_unsaved(bool now) {
    const uint64_t ticks = SDL_GetTicks();
    if (!now && ticks - last_snapshot_ms_ < kSnapshotMs) {
        return;
    }
    last_snapshot_ms_ = ticks;
    for (DocumentTab& tab : tabs_) {
        if (!tab.dirty) {
            if (tab.snapshot_hash != 0) {
                forget_snapshot(tab);
            }
            continue;
        }
        // |1: 0 means "no copy".
        const size_t hash = std::hash<std::string_view>{}(tab.text_buffer.content()) | 1U;
        if (hash != tab.snapshot_hash &&
            recovery_->store(tab.id, tab.file_path, tab.text_buffer.content())) {
            tab.snapshot_hash = hash;
        }
    }
    save_session();
}

void Application::offer_recovery() {
    const std::vector<Recovery::Snapshot> orphans = recovery_->orphans();
    if (orphans.empty()) {
        return;
    }
    const std::string message =
        orphans.size() == 1 ? tr("Hay un documento sin guardar de una sesión que no terminó bien.")
                            : tr("Hay ") + std::to_string(orphans.size()) +
                                  tr(" documentos sin guardar de sesiones que no terminaron bien.");
    const int choice =
        ask(tr("Recuperar documentos"), message,
            {{0, tr("Más tarde")}, {1, tr("Descartar")}, {2, tr("Recuperar")}}, 0, 2);
    for (const Recovery::Snapshot& snapshot : orphans) {
        if (choice == 1) {
            Recovery::discard(snapshot);
        } else if (choice == 2) {
            recover(snapshot);
        }
    }
}

void Application::recover(const Recovery::Snapshot& snapshot) {
    const std::string& path = snapshot.document_path;
    if (!path.empty() && std::filesystem::is_regular_file(path)) {
        open_file_as_tab(path);
    }
    // No file, or the tab is already taken by another copy: a new document.
    if (tabs_.empty() || active_tab().file_path != path || path.empty() || active_tab().dirty) {
        add_tab("", {});
    }
    DocumentTab& tab = active_tab();
    if (tab.file_path.empty() && !path.empty() && !std::filesystem::exists(path)) {
        tab.file_path = path;
    }
    tab.text_buffer = editor::TextBuffer(snapshot.content);
    tab.cursor = {};
    tab.undo_stack.clear();
    tab.update_dirty();
    tab.reparse();
    // The old copy is removed only once the new one exists.
    const size_t hash = std::hash<std::string_view>{}(tab.text_buffer.content()) | 1U;
    if (!tab.dirty || recovery_->store(tab.id, tab.file_path, tab.text_buffer.content())) {
        tab.snapshot_hash = tab.dirty ? hash : 0;
        Recovery::discard(snapshot);
    }
    relayout();
}

}  // namespace vellum::app
