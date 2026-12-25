// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "app/config.h"
#include "app/config_manager.h"
#include "app/legacy.h"
#include "app/recent_files.h"
#include "app/recovery.h"
#include "app/session.h"

namespace fs = std::filesystem;
using namespace vellum::app;

namespace {

struct Sandbox {
    fs::path path = fs::temp_directory_path() /
                    ("vellum-config-" +
                     std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Sandbox() { fs::create_directories(path); }
    ~Sandbox() { fs::remove_all(path); }
    Sandbox(const Sandbox&) = delete;
    Sandbox& operator=(const Sandbox&) = delete;
    [[nodiscard]] Storage storage() const {
        return {path / "config", path / "state", path / "cache"};
    }
};

void write(const fs::path& file, const std::string& text) {
    fs::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << text;
}

std::string read(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

Config parsed(const std::string& text) {
    std::vector<std::string> warnings;
    const auto config = Config::parse(text, warnings);
    REQUIRE(config.has_value());
    CHECK(warnings.empty());
    return *config;
}

std::string changed(const std::string& text, const char* key, const ConfigValue& value) {
    const auto out = Config::with_value(text, key, value);
    REQUIRE(out.has_value());
    return *out;
}

}  // namespace

TEST_CASE("Config: the template is valid and holds the defaults", "[config]") {
    const Config config = parsed(Config::template_text());
    CHECK(config.theme == ThemeMode::System);
    CHECK(config.font_size == 16.0F);
    CHECK(config.spelling == "off");
    // Uncommenting every example changes nothing.
    std::string text = Config::template_text();
    for (size_t at = text.find("\n# "); at != std::string::npos; at = text.find("\n# ", at + 1)) {
        if (text.substr(at + 3, text.find('\n', at + 3) - at - 3).find(" = ") !=
            std::string::npos) {
            text.erase(at + 1, 2);
        }
    }
    const Config all = parsed(text);
    CHECK(all.line_height == 1.55F);
    CHECK(all.reading_width == 860.0F);
    CHECK(all.language == "es");
    CHECK(all.remote_images);
}

TEST_CASE("Config: values, wrong values and broken files", "[config]") {
    std::vector<std::string> warnings;
    const auto config = Config::parse(
        "[appearance]\ntheme = \"light\"\nfont = \"Noto Serif\"\nfont_size = 500\nmargin = nan\n"
        "reading_width = 800\n[editor]\nautosave = true\nspelling = \"../x\"\n"
        "[network]\nremote_images = false\nother = 1\n[unknown]\n",
        warnings);
    REQUIRE(config.has_value());
    CHECK(config->theme == ThemeMode::Light);
    CHECK(config->font == "Noto Serif");
    CHECK(config->font_size == 16.0F);
    CHECK(config->margin == 24.0F);
    CHECK(config->reading_width == 800.0F);
    CHECK(config->autosave);
    CHECK(config->spelling == "off");
    CHECK_FALSE(config->remote_images);
    CHECK(warnings.size() == 4);

    warnings.clear();
    CHECK_FALSE(Config::parse("[appearance\n", warnings).has_value());
    CHECK(warnings.size() == 1);
}

TEST_CASE("Config: changing a value keeps everything else", "[config]") {
    const char* theme = "appearance.theme";
    CHECK(changed("# mine\n[appearance]\ntheme = 'light'  # why\nmargin = 9\n", theme, "dark") ==
          "# mine\n[appearance]\ntheme = \"dark\"  # why\nmargin = 9\n");
    // Accents before the value do not shift it.
    CHECK(changed("[appearance]\nfont = \"Ñandú\" # é\n", "appearance.font", "A \"b\"") ==
          "[appearance]\nfont = \"A \\\"b\\\"\" # é\n");
    CHECK(changed("[appearance]\n# theme = \"system\"\n[editor]\n", theme, "dark") ==
          "[appearance]\n# theme = \"system\"\ntheme = \"dark\"\n[editor]\n");
    CHECK(changed("", "editor.autosave", true) == "\n[editor]\nautosave = true\n");
    CHECK(changed("[editor]", "editor.autosave", false) == "[editor]\nautosave = false\n");
    CHECK(parsed(changed("appearance.margin = 30\n", theme, "dark")).margin == 30.0F);
    CHECK(parsed(changed(Config::template_text(), "appearance.font_size", 18.0)).font_size ==
          18.0F);
    // Nothing is written when it cannot be done without damage.
    CHECK_FALSE(Config::with_value("appearance = { margin = 9 }\n", theme, "dark"));
    CHECK_FALSE(Config::with_value("[appearance\n", theme, "dark"));
}

TEST_CASE("ConfigManager: reads, writes and protects the file", "[config]") {
    const Sandbox sandbox;
    ConfigManager settings(sandbox.storage().config_file());
    std::vector<std::string> warnings;
    CHECK_FALSE(settings.reload(warnings));  // no file: the defaults
    CHECK_FALSE(settings.get().autosave);

    CHECK(settings.set("editor.autosave", true).empty());
    CHECK(settings.get().autosave);
    CHECK(read(settings.file()).starts_with("# vellum settings"));
    CHECK_FALSE(settings.reload(warnings));  // unchanged

    write(settings.file(), "[editor\n");  // broken by hand
    CHECK(settings.reload(warnings));
    CHECK(settings.get().autosave);  // the last good values stay
    CHECK_FALSE(settings.set("editor.autosave", false).empty());
    CHECK(read(settings.file()) == "[editor\n");
}

TEST_CASE("Legacy files are converted once and nothing is lost", "[config]") {
    const Sandbox sandbox;
    const Storage storage = sandbox.storage();
    const fs::path old = storage.config;
    write(old / "config",
          "# mio\ntema = claro\ntamano = 18\ninterlineado = 1.6\nautoguardado = si\n"
          "corrector = es\nidioma = sistema\nimagenes_remotas = no\n");
    write(old / "session.txt", "window 900 700\nmaximized 0\nzoom 1.5\ntab 2 0.5 /a b.md\n");
    write(old / "recent_files.txt", "/uno.md\n/dos.md\n");
    write(old / "diccionario.txt", "vellum\n");
    {
        // A copy of unsaved work whose program is gone.
        auto gone = std::make_unique<Recovery>((old / "recovery").string());
        REQUIRE(gone->store(1, "/a b.md", "unsaved"));
    }

    migrate_legacy(old, storage);

    ConfigManager settings(storage.config_file());
    std::vector<std::string> warnings;
    CHECK(settings.reload(warnings));
    CHECK(warnings.empty());
    CHECK(settings.get().theme == ThemeMode::Light);
    CHECK(settings.get().font_size == 18.0F);
    CHECK(settings.get().line_height == 1.6F);
    CHECK(settings.get().autosave);
    CHECK(settings.get().spelling == "es");
    CHECK(settings.get().language == "system");
    CHECK_FALSE(settings.get().remote_images);
    CHECK(read(storage.config_file()).find("line_height = 1.6\n") != std::string::npos);

    const Session session = Session::parse(read(storage.session_file()));
    CHECK(session.width == 900);
    CHECK_FALSE(session.maximized);
    CHECK(session.tabs == std::vector<Session::Tab>{{"/a b.md", 2, 0.5F}});
    RecentFiles recent;
    recent.load(storage.recent_file());
    CHECK(recent.paths() == std::vector<std::string>{"/uno.md", "/dos.md"});
    CHECK(read(storage.dictionary_file()) == "vellum\n");
    const Recovery now(storage.recovery_folder().string());
    const auto copies = now.orphans();
    REQUIRE(copies.size() == 1);
    CHECK(copies[0].content == "unsaved");

    CHECK(fs::exists(old / "config.old"));
    CHECK(fs::exists(old / "session.txt.old"));
    CHECK_FALSE(fs::exists(old / "config"));

    write(old / "config", "tema = oscuro\n");  // never over what already exists
    migrate_legacy(old, storage);
    ConfigManager again(storage.config_file());
    CHECK(again.reload(warnings));
    CHECK(again.get().theme == ThemeMode::Light);
}
