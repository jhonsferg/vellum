// SPDX-License-Identifier: MIT
// Images pasted or dropped on the editor, and autosave.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <ctime>
#include <filesystem>

#include "app/application.h"
#include "app/file_io.h"
#include "i18n/i18n.h"
#include "platform/sdl_ptr.h"
#include "render/image_store.h"

namespace vellum::app {

namespace fs = std::filesystem;

namespace {

constexpr uint64_t kAutosaveDelayMs = 1000;
constexpr size_t kMaxPasted = 64U * 1024U * 1024U;

}  // namespace

bool is_image_file(const std::string& path) {
    std::string extension = fs::path(path).extension().string();
    std::ranges::transform(extension, extension.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
           extension == ".gif" || extension == ".webp" || extension == ".svg" ||
           extension == ".bmp";
}

// Writes "![text](path)" at the cursor, with the path relative to the document.
void Application::insert_image_reference(const std::string& file) {
    DocumentTab& tab = active_tab();
    // Relative, so that the folder can be moved as a whole.
    const std::string base = base_dir(tab);
    std::error_code error;
    std::string path = base.empty() ? file : fs::relative(file, base, error).generic_string();
    if (path.empty()) {
        path = file;
    }
    if (path.find_first_of(" ()") != std::string::npos) {
        path = "<" + path + ">";
    }
    const size_t from = tab.cursor.selection_start();
    const size_t to = tab.cursor.selection_end();
    const std::string alt = from < to ? tab.selection_text() : fs::path(file).stem().string();
    apply_edit({from, to, "![" + alt + "](" + path + ")", from + 2, from + 2 + alt.size()});
}

// Saves the clipboard image next to the document. false if there was none.
bool Application::paste_image() {
    // Some programs, many on Windows, offer only a bitmap: it is saved as PNG too.
    const bool png_offered = SDL_HasClipboardData("image/png");
    if (!png_offered && !SDL_HasClipboardData("image/bmp")) {
        return false;
    }
    const DocumentTab& tab = active_tab();
    if (tab.file_path.empty()) {
        notify(tr("Guarda el documento antes de pegar imágenes"));
        return true;
    }
    size_t size = 0;
    const platform::SdlPtr<void> data(
        SDL_GetClipboardData(png_offered ? "image/png" : "image/bmp", &size));
    std::string png;
    if (data != nullptr && size > 0 && size <= kMaxPasted) {
        png = png_offered ? std::string(static_cast<const char*>(data.get()), size)
                          : render::to_png(data.get(), size);
    }
    if (png.empty()) {
        notify(tr("No se pudo leer la imagen del portapapeles"));
        return true;
    }

    const fs::path folder = fs::path(base_dir(tab)) / "imagenes";
    std::error_code error;
    fs::create_directories(folder, error);
    char stamp[32] = "";
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &local);
    fs::path target = folder / ("pegada-" + std::string(stamp) + ".png");
    for (int n = 2; fs::exists(target, error); ++n) {
        target = folder / ("pegada-" + std::string(stamp) + "-" + std::to_string(n) + ".png");
    }
    const std::string failed = write_atomic(target.string(), png, false);
    if (!failed.empty()) {
        notify(tr("No se pudo guardar la imagen: ") + tr(failed));
        return true;
    }
    insert_image_reference(target.string());
    return true;
}

void Application::toggle_autosave() {
    const bool on = !config_.autosave;
    if (save_setting("autoguardado", on ? "si" : "no")) {
        notify(on ? tr("Autoguardado activado") : tr("Autoguardado desactivado"));
    }
}

// Saves whatever has been unchanged for a moment. Never overwrites others' changes.
void Application::autosave() {
    if (!config_.autosave || in_dialog_) {
        return;
    }
    const uint64_t now = SDL_GetTicks();
    for (DocumentTab& tab : tabs_) {
        if (!tab.dirty || tab.file_path.empty()) {
            continue;
        }
        const std::pair<uint64_t, uint64_t> key{tab.id, tab.revision};
        if (key != autosave_key_) {
            autosave_key_ = key;
            autosave_since_ms_ = now;
            return;
        }
        // One attempt per version: if it fails or conflicts, the user decides.
        if (now - autosave_since_ms_ < kAutosaveDelayMs || autosaved_key_ == key) {
            return;
        }
        autosaved_key_ = key;
        std::string error;
        if (tab.check_disk(true) != DiskState::Unchanged) {
            notify(tr("No se autoguarda: el archivo cambió en disco"));
        } else if (!tab.save(&error)) {
            notify(tr("No se pudo autoguardar: ") + tr(error));
        } else {
            forget_snapshot(tab);
            if (tab.file_path == config_path()) {
                load_config();
            }
            needs_redraw_ = true;
        }
        return;  // one at a time
    }
}

}  // namespace vellum::app
