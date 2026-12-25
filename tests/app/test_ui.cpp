// SPDX-License-Identifier: MIT
#include <SDL3/SDL_keycode.h>

#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>

#include "i18n/i18n.h"
#include "render/theme.h"
#include "ui/chrome.h"
#include "ui/command_palette.h"
#include "ui/custom_menu.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"

using vellum::ui::Chrome;
using vellum::ui::CustomMenu;

TEST_CASE("Los menús se manejan con el teclado", "[ui]") {
    CustomMenu menu;
    menu.build_default_menu();
    int opened = 0;
    int undone = 0;
    vellum::ui::MenuCallbacks callbacks;
    callbacks.on_open = [&] { ++opened; };
    callbacks.on_undo = [&] { ++undone; };
    menu.set_callbacks(callbacks);
    using Key = CustomMenu::Key;

    REQUIRE(menu.handle_click(20.0F, 17.0F, 1280.0F));  // File
    menu.handle_key(Key::Down);
    menu.handle_key(Key::Down);
    menu.handle_key(Key::Activate);
    CHECK(opened == 1);
    CHECK_FALSE(menu.is_open());

    menu.handle_click(20.0F, 17.0F, 1280.0F);
    menu.handle_key(Key::Right);  // Edit
    menu.handle_key(Key::Down);
    menu.handle_key(Key::Activate);
    CHECK(undone == 1);

    menu.handle_click(20.0F, 17.0F, 1280.0F);
    menu.handle_key(Key::Close);
    CHECK_FALSE(menu.is_open());
}

TEST_CASE("El selector de modo tiene tres segmentos", "[ui]") {
    using Segment = Chrome::Segment;
    CHECK(Chrome::hit_test_mode(1280.0F - 170.0F, 55.0F, 1280.0F) == Segment::Preview);
    CHECK(Chrome::hit_test_mode(1280.0F - 100.0F, 55.0F, 1280.0F) == Segment::Split);
    CHECK(Chrome::hit_test_mode(1280.0F - 30.0F, 55.0F, 1280.0F) == Segment::Edit);
    CHECK_FALSE(Chrome::hit_test_mode(600.0F, 55.0F, 1280.0F));
    CHECK_FALSE(Chrome::hit_test_mode(1250.0F, 17.0F, 1280.0F));
}

TEST_CASE("La paleta busca sin acentos y prefiere lo más parecido", "[ui]") {
    using Palette = vellum::ui::CommandPalette;
    CHECK(Palette::score("Índice de encabezados", "indice"));
    CHECK(Palette::score("Exportar a PDF…", "epdf"));
    CHECK_FALSE(Palette::score("Guardar", "xyz"));
    CHECK(*Palette::score("Abrir", "ab") > *Palette::score("Acercar hasta el borde", "ab"));

    Palette palette;
    palette.open({{"Guardar", ""}, {"Configuración…", ""}, {"Salir", ""}});
    palette.type("configuracion");
    CHECK(palette.selected() == 1U);
    palette.type("zz");
    CHECK_FALSE(palette.selected());
    palette.backspace();
    palette.backspace();
    CHECK(palette.selected() == 1U);
}

TEST_CASE("Los recientes van en un submenú de Archivo", "[ui]") {
    CustomMenu menu;
    menu.build_default_menu();
    menu.update_recent_menu({"/tmp/a/uno.md", "/tmp/b/dos.md"});
    size_t opened = 99;
    vellum::ui::MenuCallbacks callbacks;
    callbacks.on_open_recent = [&](size_t index) { opened = index; };
    menu.set_callbacks(callbacks);
    using Key = CustomMenu::Key;

    menu.handle_click(20.0F, 17.0F, 1280.0F);
    for (int i = 0; i < 3; ++i) {
        menu.handle_key(Key::Down);  // New, Open, Recent
    }
    menu.handle_key(Key::Right);
    CHECK(menu.submenu_open());
    menu.handle_key(Key::Down);
    menu.handle_key(Key::Activate);
    CHECK(opened == 1);
    CHECK_FALSE(menu.is_open());

    bool listed = false;
    for (const auto& command : menu.commands()) {
        listed = listed || command.title == "Abrir reciente: dos.md";
    }
    CHECK(listed);
}

namespace {

vellum::platform::InputEvent pressed(int key) {
    vellum::platform::InputEvent event;
    event.type = vellum::platform::InputEventType::KeyDown;
    event.key_code = key;
    return event;
}

vellum::platform::InputEvent typed(const std::string& text) {
    vellum::platform::InputEvent event;
    event.type = vellum::platform::InputEventType::TextInput;
    event.text = text;
    return event;
}

}  // namespace

TEST_CASE("El diálogo de aviso responde con teclado y ratón", "[ui]") {
    const vellum::render::Theme theme = vellum::render::default_theme();
    const auto make = [&] {
        return vellum::ui::MessageDialog(theme, "Título", "Mensaje",
                                         {{0, "Cancelar"}, {1, "Descartar"}, {2, "Guardar"}}, 0, 2);
    };
    CHECK(make().handle(pressed(SDLK_RETURN), 1280, 800) == 2);
    CHECK(make().handle(pressed(SDLK_ESCAPE), 1280, 800) == 0);
    auto dialog = make();
    CHECK_FALSE(dialog.handle(pressed(SDLK_LEFT), 1280, 800));
    CHECK(dialog.handle(pressed(SDLK_RETURN), 1280, 800) == 1);
    const SkRect button = dialog.button_rect(0, 1280, 800);
    vellum::platform::InputEvent click;
    click.type = vellum::platform::InputEventType::MouseButtonDown;
    click.mouse_button = 1;
    click.mouse_x = button.centerX();
    click.mouse_y = button.centerY();
    CHECK(dialog.handle(click, 1280, 800) == 0);
}

#ifdef _WIN32
TEST_CASE("Por encima de la raíz de una unidad el selector enseña las unidades", "[ui]") {
    using vellum::ui::FileDialog;
    const std::filesystem::path root = std::filesystem::temp_directory_path().root_path();
    FileDialog open(FileDialog::Mode::Open, "Abrir", root, {}, {".md"});
    CHECK_FALSE(open.handle(pressed(SDLK_BACKSPACE), 1280, 800));
    CHECK(open.folder().empty());
    REQUIRE_FALSE(open.entries().empty());
    CHECK(open.entries().front().name.ends_with(":\\"));
    CHECK_FALSE(open.handle(pressed(SDLK_RETURN), 1280, 800));  // back into the selected one
    CHECK(open.folder() == root);
}
#endif

TEST_CASE("El selector de archivos abre y guarda", "[ui]") {
    namespace fs = std::filesystem;
    using vellum::ui::FileDialog;
    const fs::path root = fs::temp_directory_path() / "vellum-selector";
    fs::remove_all(root);
    fs::create_directories(root / "notas");
    for (const char* name : {"uno.md", "dos.md", "foto.png", ".oculto.md", "notas/tres.md"}) {
        std::ofstream(root / name) << "x";
    }

    FileDialog open(FileDialog::Mode::Open, "Abrir", root, {}, {".md"});
    REQUIRE(open.entries().size() == 3);  // notas, dos.md, uno.md
    CHECK(open.entries().front().folder);
    CHECK_FALSE(open.handle(pressed(SDLK_RETURN), 1280, 800));  // enters notas
    CHECK(open.folder() == root / "notas");
    CHECK_FALSE(open.handle(pressed(SDLK_BACKSPACE), 1280, 800));  // goes back up
    CHECK(open.folder() == root);
    CHECK_FALSE(open.handle(typed("UNO"), 1280, 800));
    CHECK(open.handle(pressed(SDLK_RETURN), 1280, 800) == (root / "uno.md").string());
    CHECK(open.handle(pressed(SDLK_ESCAPE), 1280, 800) == std::string());

    FileDialog save(FileDialog::Mode::Save, "Guardar", root, "uno.md", {".md"});
    // Replacing asks for confirmation.
    CHECK_FALSE(save.handle(pressed(SDLK_RETURN), 1280, 800));
    CHECK(save.confirming());
    CHECK(save.handle(pressed(SDLK_RETURN), 1280, 800) == (root / "uno.md").string());
    CHECK_FALSE(save.handle(pressed(SDLK_BACKSPACE), 1280, 800));
    CHECK_FALSE(save.confirming());
    CHECK_FALSE(save.handle(typed("x"), 1280, 800));
    CHECK(save.handle(pressed(SDLK_RETURN), 1280, 800) == (root / "uno.mx").string());
    fs::remove_all(root);
}

TEST_CASE("Los menús van por propósito y marcan lo activo", "[ui]") {
    CustomMenu menu;
    menu.build_default_menu();
    std::string titles;
    for (const auto& submenu : menu.menus()) {
        titles += submenu.title + " ";
    }
    CHECK(titles == "Archivo Edición Formato Insertar Ver Ir Herramientas Ayuda ");

    menu.set_checked(CustomMenu::kThemeDark, true);
    menu.set_enabled(CustomMenu::kInsertTable, false);
    bool themed = false;
    bool table = false;
    for (const auto& command : menu.commands()) {
        themed = themed || command.title == "Tema: Oscuro";
        table = table || command.title == "Tabla";
    }
    CHECK(themed);
    CHECK_FALSE(table);

    int asked = -1;
    vellum::ui::MenuCallbacks callbacks;
    callbacks.on_command = [&](int id) { asked = id; };
    menu.set_callbacks(callbacks);
    menu.activate(CustomMenu::kNextHeading);
    CHECK(asked == CustomMenu::kNextHeading);
}

TEST_CASE("La interfaz se puede poner en inglés", "[ui]") {
    vellum::set_language(vellum::Language::English);
    vellum::ui::CustomMenu english;
    english.build_default_menu();
    CHECK(english.menus().front().title == "File");
    CHECK(std::string(vellum::tr("Guardar como…")) == "Save as…");
    CHECK(std::string(vellum::tr("sin traducir")) == "sin traducir");
    vellum::set_language(vellum::Language::Spanish);
    english.retranslate();
    const vellum::ui::CustomMenu& spanish = english;
    CHECK(spanish.menus().front().title == "Archivo");
}
