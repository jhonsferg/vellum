// SPDX-License-Identifier: MIT
#include "app/legacy.h"

#include <charconv>
#include <cmath>
#include <map>
#include <sstream>
#include <string>
#include <system_error>

#include "app/config_manager.h"
#include "app/file_io.h"
#include "app/recent_files.h"
#include "app/recovery.h"
#include "app/session.h"

namespace vellum::app {

namespace {

namespace fs = std::filesystem;

std::string_view trim(std::string_view s) {
    const size_t first = s.find_first_not_of(" \t\r");
    return first == std::string_view::npos
               ? std::string_view()
               : s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

// The old settings had "key = value" lines with Spanish names.
void convert_settings(std::string_view text, ConfigManager& settings) {
    static const std::map<std::string_view, std::string_view> kKeys{
        {"tema", "appearance.theme"},
        {"fuente", "appearance.font"},
        {"fuente_mono", "appearance.monospace_font"},
        {"tamano", "appearance.font_size"},
        {"interlineado", "appearance.line_height"},
        {"margen", "appearance.margin"},
        {"ancho_lectura", "appearance.reading_width"},
        {"autoguardado", "editor.autosave"},
        {"corrector", "editor.spelling"},
        {"idioma", "general.language"},
        {"imagenes_remotas", "network.remote_images"}};
    std::map<std::string_view, std::string_view> values;  // the last line wins
    std::istringstream lines{std::string(text)};
    for (std::string line; std::getline(lines, line);) {
        const std::string_view body = trim(line);
        const size_t equals = body.find('=');
        if (body.starts_with('#') || equals == std::string_view::npos) {
            continue;
        }
        const auto key = kKeys.find(trim(body.substr(0, equals)));
        const std::string_view value = trim(body.substr(equals + 1));
        if (key == kKeys.end() || value.empty()) {
            continue;
        }
        const std::string_view name = key->second;
        ConfigValue converted = std::string(value);
        float number = 0.0F;
        const auto [end, error] =
            std::from_chars(value.data(), value.data() + value.size(), number);
        const bool numeric = name == "appearance.font_size" || name == "appearance.line_height" ||
                             name == "appearance.margin" || name == "appearance.reading_width";
        if (numeric) {
            if (error != std::errc() || end != value.data() + value.size() ||
                !std::isfinite(number)) {
                continue;
            }
            // Through text, so that 1.55 is not written as 1.5499999523.
            double exact = 0.0;
            std::from_chars(value.data(), value.data() + value.size(), exact);
            converted = exact;
        } else if (name == "editor.autosave" || name == "network.remote_images") {
            converted = value != "no";
        } else if (value == "sistema") {
            converted = std::string("system");
        } else if (value == "claro") {
            converted = std::string("light");
        } else if (value == "oscuro") {
            converted = std::string("dark");
        } else if (name == "editor.spelling" && value == "no") {
            converted = std::string("off");
        }
        (void)settings.set(name, converted);
    }
}

Session convert_session(std::string_view text) {
    Session session;
    std::istringstream lines{std::string(text)};
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string key;
        words >> key;
        int on = 0;
        if (key == "window") {
            words >> session.width >> session.height;
        } else if (key == "maximized") {
            session.maximized = !(words >> on && on == 0);
        } else if (key == "zoom") {
            words >> session.zoom;
        } else if (key == "outline") {
            session.outline = words >> on && on == 1;
        } else if (key == "split") {
            session.split = words >> on && on == 1;
        } else if (key == "focus") {
            session.focus = words >> on && on == 1;
        } else if (key == "live") {
            session.live_editing = words >> on && on == 1;
        } else if (key == "typewriter") {
            session.typewriter = words >> on && on == 1;
        } else if (key == "files") {
            session.files_panel = words >> on && on == 1;
        } else if (key == "active") {
            words >> session.active;
        } else if (key == "tab") {
            Session::Tab tab;
            words >> tab.block >> tab.fraction;
            if (words && words.get() == ' ' && std::getline(words, tab.path)) {
                session.tabs.push_back(std::move(tab));
            }
        }
    }
    // The same limits as for the new file.
    return Session::parse(session.serialize());
}

// Reads an old file whose replacement does not exist yet.
std::optional<std::string> pending(const fs::path& old_file, const fs::path& new_file) {
    std::error_code ignored;
    if (!fs::is_regular_file(old_file, ignored) || fs::exists(new_file, ignored)) {
        return std::nullopt;
    }
    std::string error;
    return read_text(old_file.string(), error);
}

void retire(const fs::path& old_file) {
    std::error_code ignored;
    fs::rename(old_file, fs::path(old_file) += ".old", ignored);
}

void move_file(const fs::path& from, const fs::path& to) {
    std::error_code error;
    fs::rename(from, to, error);
    if (error && fs::copy_file(from, to, error)) {  // another file system
        fs::remove(from, error);
    }
}

}  // namespace

void migrate_legacy(const fs::path& old_folder, const Storage& storage) {
    std::error_code ignored;
    if (const auto text = pending(old_folder / "config", storage.config_file())) {
        ConfigManager settings(storage.config_file());
        (void)settings.ensure_file();
        convert_settings(*text, settings);
        retire(old_folder / "config");
    }
    if (const auto text = pending(old_folder / "session.txt", storage.session_file())) {
        fs::create_directories(storage.state, ignored);
        if (write_atomic(storage.session_file().string(), convert_session(*text).serialize(), false)
                .empty()) {
            retire(old_folder / "session.txt");
        }
    }
    if (const auto text = pending(old_folder / "recent_files.txt", storage.recent_file())) {
        RecentFiles recent;
        std::istringstream lines(*text);
        std::vector<std::string> paths;
        for (std::string line; std::getline(lines, line);) {
            if (!line.empty()) {
                paths.push_back(line);
            }
        }
        for (auto path = paths.rbegin(); path != paths.rend(); ++path) {
            recent.add(*path);
        }
        if (recent.save(storage.recent_file())) {
            retire(old_folder / "recent_files.txt");
        }
    }
    const fs::path words = old_folder / "diccionario.txt";
    if (fs::is_regular_file(words, ignored) && !fs::exists(storage.dictionary_file(), ignored)) {
        fs::create_directories(storage.config, ignored);
        move_file(words, storage.dictionary_file());
    }
    const fs::path copies = old_folder / "recovery";
    if (copies != storage.recovery_folder() && fs::is_directory(copies, ignored)) {
        fs::create_directories(storage.recovery_folder(), ignored);
        fs::permissions(storage.recovery_folder(), fs::perms::owner_all, ignored);
        {
            // Only those of processes that are gone; a running one keeps its own.
            Recovery old(copies.string());
            for (const Recovery::Snapshot& copy : old.orphans()) {
                move_file(copy.file, storage.recovery_folder() / fs::path(copy.file).filename());
            }
            old.clear();
        }
        fs::remove(copies, ignored);  // only if nothing is left
    }
}

}  // namespace vellum::app
