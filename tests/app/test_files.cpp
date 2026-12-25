// SPDX-License-Identifier: MIT
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "app/worker.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/resource.h>
#include <unistd.h>
#endif

#include "app/config.h"
#include "app/document_tab.h"
#include "app/file_io.h"
#include "app/history.h"
#include "app/recovery.h"
#include "app/session.h"

namespace fs = std::filesystem;
#include "platform/paths.h"

using namespace vellum::app;

namespace {

// A folder of this process, removed on exit.
struct Folder {
    fs::path path;
    Folder() {
        static int next = 0;
        path = fs::temp_directory_path() /
               ("vellum_files_" + std::to_string(vellum::platform::process_id()) + "_" +
                std::to_string(++next));
        fs::remove_all(path);
        fs::create_directories(path);
    }
    ~Folder() {
        std::error_code error;
        fs::permissions(path, fs::perms::owner_all, error);
        fs::remove_all(path, error);
    }
    [[nodiscard]] std::string file(const char* name) const { return (path / name).string(); }
    [[nodiscard]] size_t entries() const {
        return static_cast<size_t>(
            std::distance(fs::directory_iterator(path), fs::directory_iterator{}));
    }
};

void put(const std::string& path, std::string_view text) {
    std::ofstream(path, std::ios::binary) << text;
}

std::string get(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// Changes the content and makes sure the date differs from the previous one.
void put_later(const std::string& path, std::string_view text) {
    const auto before = fs::last_write_time(path);
    put(path, text);
    fs::last_write_time(path, before + std::chrono::seconds(5));
}

DocumentTab open(const std::string& path) {
    DocumentTab tab;
    std::string error;
    tab.load(read_text(path, error).value_or(""), path);
    return tab;
}

}  // namespace

TEST_CASE("Guardar conserva BOM y finales de línea", "[files]") {
    const Folder dir;
    const std::string path = dir.file("a.md");
    put(path, "\xEF\xBB\xBFuno\r\ndos\r\n");
    DocumentTab tab = open(path);
    CHECK(tab.text_buffer.content() == "uno\ndos\n");
    tab.move_cursor(0, false);
    tab.insert_text("cero\n");
    REQUIRE(tab.save());
    CHECK(get(path) ==
          "\xEF\xBB\xBF"
          "cero\r\nuno\r\ndos\r\n");
    CHECK_FALSE(tab.dirty);
}

#ifndef _WIN32
#ifndef _WIN32
TEST_CASE("La escritura atómica respeta permisos y enlaces", "[files]") {
    const Folder dir;
    const std::string real = dir.file("real.md");
    const std::string link = dir.file("enlace.md");
    put(real, "antes");
    fs::permissions(real, fs::perms::owner_read | fs::perms::owner_write);
    fs::create_symlink("real.md", link);

    CHECK(write_atomic(link, "después").empty());
    CHECK(fs::is_symlink(link));
    CHECK(get(real) == "después");
    CHECK(fs::status(real).permissions() == (fs::perms::owner_read | fs::perms::owner_write));
    CHECK(dir.entries() == 2);  // no temporary files

    CHECK(write_atomic(dir.file("nuevo.md"), "x").empty());
    CHECK(get(dir.file("nuevo.md")) == "x");
}
#endif

TEST_CASE("Si no se puede escribir, el original queda intacto", "[files]") {
    if (::geteuid() == 0) {
        SKIP("root ignora los permisos");
    }
    const Folder dir;
    const std::string path = dir.file("a.md");
    put(path, "intacto");

    SECTION("fichero de solo lectura") {
        fs::permissions(path, fs::perms::owner_read);
        CHECK_FALSE(write_atomic(path, "otro").empty());
    }
    SECTION("carpeta de solo lectura") {
        fs::permissions(dir.path, fs::perms::owner_read | fs::perms::owner_exec);
        CHECK_FALSE(write_atomic(path, "otro").empty());
    }
    SECTION("disco lleno a mitad de escritura") {
        // The file size limit produces a real write() failure.
        const auto previous_handler = std::signal(SIGXFSZ, SIG_IGN);
        rlimit previous{};
        REQUIRE(::getrlimit(RLIMIT_FSIZE, &previous) == 0);
        const rlimit small{1024, previous.rlim_max};
        REQUIRE(::setrlimit(RLIMIT_FSIZE, &small) == 0);
        const std::string error = write_atomic(path, std::string(100000, 'x'));
        ::setrlimit(RLIMIT_FSIZE, &previous);
        std::signal(SIGXFSZ, previous_handler);
        CHECK_FALSE(error.empty());
    }
    fs::permissions(dir.path, fs::perms::owner_all);
    CHECK(get(path) == "intacto");
    CHECK(dir.entries() == 1);
}
#endif

TEST_CASE("No se abren carpetas, binarios ni ficheros enormes", "[files]") {
    const Folder dir;
    std::string error;
    CHECK_FALSE(read_text(dir.path.string(), error));
    CHECK_FALSE(read_text(dir.file("no-existe.md"), error));
    put(dir.file("bin"), std::string_view("a\0b", 3));
    CHECK_FALSE(read_text(dir.file("bin"), error));
    CHECK(error == "no es un fichero de texto");
    put(dir.file("big.md"), "");
    fs::resize_file(dir.file("big.md"), kMaxDocumentBytes + 1);
    CHECK_FALSE(read_text(dir.file("big.md"), error));
}

TEST_CASE("Se detectan los cambios hechos por otros programas", "[files][disk]") {
    const Folder dir;
    const std::string path = dir.file("a.md");
    put(path, "original\n");
    DocumentTab tab = open(path);
    CHECK(tab.check_disk() == DiskState::Unchanged);

    SECTION("mismo contenido con otra fecha no es un cambio") {
        put_later(path, "original\n");
        CHECK(tab.check_disk() == DiskState::Unchanged);
    }
    SECTION("cambio: recargar conserva posición y deja el cursor en un carácter") {
        tab.move_cursor(1, false);
        tab.scroll_offset = 40.0F;
        put_later(path, "ñandú\n");
        CHECK(tab.check_disk() == DiskState::Changed);
        REQUIRE(tab.reload());
        CHECK(tab.text_buffer.content() == "ñandú\n");
        CHECK(tab.cursor.position == 0);  // byte 1 fell inside the ñ
        CHECK(tab.scroll_offset == 40.0F);
        CHECK(tab.check_disk() == DiskState::Unchanged);
    }
    SECTION("conservar lo mío no repite el aviso, pero guardar lo vuelve a ver") {
        tab.insert_text("mío ");
        put_later(path, "de otro\n");
        CHECK(tab.check_disk() == DiskState::Changed);
        tab.ignore_disk_version();
        CHECK(tab.check_disk() == DiskState::Unchanged);
        CHECK(tab.check_disk(true) == DiskState::Changed);
        CHECK(tab.dirty);
    }
    SECTION("mismo tamaño y fecha: al guardar se compara el contenido") {
        const auto when = fs::last_write_time(path);
        put(path, "ORIGINAL\n");
        fs::last_write_time(path, when);
        CHECK(tab.check_disk() == DiskState::Unchanged);
        CHECK(tab.check_disk(true) == DiskState::Changed);
    }
    SECTION("otro programa guarda justo lo que hay en pantalla") {
        tab.insert_text("x");
        put_later(path, "xoriginal\n");
        CHECK(tab.check_disk() == DiskState::Unchanged);
        CHECK_FALSE(tab.dirty);
    }
    SECTION("borrado: queda sin guardar y guardar lo recrea") {
        fs::remove(path);
        CHECK(tab.check_disk() == DiskState::Deleted);
        tab.mark_missing();
        CHECK(tab.check_disk() == DiskState::Unchanged);
        tab.insert_text("a");
        tab.undo();
        CHECK(tab.dirty);  // undoing does not count as saved
        REQUIRE(tab.save());
        CHECK(get(path) == "original\n");
        CHECK_FALSE(tab.dirty);
    }
    SECTION("sustituido por algo que no se puede leer") {
        put_later(path, std::string_view("\0", 1));
        CHECK(tab.check_disk() == DiskState::Unreadable);
        CHECK_FALSE(tab.reload());
        CHECK(tab.text_buffer.content() == "original\n");
    }
}

TEST_CASE("Las copias de recuperación solo se ofrecen si su sesión murió", "[recovery]") {
    const Folder dir;
    auto first = std::make_unique<Recovery>(dir.path.string());
    REQUIRE(first->store(1, "/tmp/doc.md", "sin guardar\nsegunda"));
    REQUIRE(first->store(2, "", "nuevo"));
    REQUIRE(first->store(2, "", "nuevo v2"));

    Recovery second(dir.path.string());
    CHECK(second.orphans().empty());  // the first one is still alive
    first.reset();                    // dies without cleaning up
    const auto orphans = second.orphans();
    REQUIRE(orphans.size() == 2);
    CHECK(orphans[0].document_path == "/tmp/doc.md");
    CHECK(orphans[0].content == "sin guardar\nsegunda");
    CHECK(orphans[1].document_path.empty());
    CHECK(orphans[1].content == "nuevo v2");
#ifndef _WIN32  // on Windows the folder of the user's profile keeps others out
    CHECK((fs::status(orphans[0].file).permissions() & fs::perms::others_read) == fs::perms::none);
#endif
    for (const auto& snapshot : orphans) {
        Recovery::discard(snapshot);
    }
    CHECK(second.orphans().empty());
    second.clear();
    CHECK(dir.entries() == 0);
}

TEST_CASE("La sesión se guarda y se lee, ignorando lo corrupto", "[session]") {
    Session session;
    session.width = 900;
    session.height = 700;
    session.zoom = 1.5F;
    session.active = 1;
    session.tabs = {{"/a b/uno.md", 3, 0.25F}, {"/dos.md", 0, 0.0F}};
    const Session read = Session::parse(session.serialize());
    CHECK(read.width == 900);
    CHECK(read.zoom == 1.5F);
    CHECK(read.active == 1);
    CHECK(read.tabs == session.tabs);

    const Session bad =
        Session::parse("window -5 99999999\nzoom nan\nactive x\ntab\ntab 1 2\ntab a b c\nbasura\n");
    CHECK(bad.width == 0);
    CHECK(bad.zoom == 1.0F);
    CHECK(bad.tabs.empty());
}

TEST_CASE("La sesión recuerda si la ventana estaba maximizada", "[session]") {
    CHECK(Session::parse("").maximized);  // la primera vez, a pantalla completa
    CHECK(Session::parse("window 900 700\n").maximized);
    Session session;
    session.maximized = false;
    CHECK_FALSE(Session::parse(session.serialize()).maximized);
    session.maximized = true;
    CHECK(Session::parse(session.serialize()).maximized);
}

TEST_CASE("Reemplazar se deshace y rehace en un solo paso", "[files][replace]") {
    DocumentTab tab;
    tab.load("uno dos uno\n");
    const auto before = tab.revision;
    tab.replace_range(0, 11, "tres dos tres");
    CHECK(tab.text_buffer.content() == "tres dos tres\n");
    CHECK(tab.revision != before);
    tab.insert_text("!");
    tab.undo();
    tab.undo();
    CHECK(tab.text_buffer.content() == "uno dos uno\n");
    CHECK_FALSE(tab.dirty);
    tab.redo();
    CHECK(tab.text_buffer.content() == "tres dos tres\n");
    tab.replace_range(0, 4, "");  // delete only
    tab.undo();
    CHECK(tab.text_buffer.content() == "tres dos tres\n");
}

TEST_CASE("Volver y avanzar", "[history]") {
    vellum::app::History history;
    const auto place = [](uint64_t id) { return vellum::app::Place{id, {}, {}}; };
    CHECK_FALSE(history.back(place(1)));
    history.visit(place(1));
    history.visit(place(2));
    CHECK(history.back(place(3))->tab == 2);
    CHECK(history.back(place(2))->tab == 1);
    CHECK(history.forward(place(1))->tab == 2);
    history.visit(place(2));  // a new jump discards "forward"
    CHECK_FALSE(history.forward(place(9)));
}

TEST_CASE("Configuración: lectura, avisos y cambio de una clave", "[config]") {
    using vellum::app::Config;
    using vellum::app::ThemeMode;
    std::vector<std::string> warnings;
    const Config defaults = Config::parse(Config::template_text(), warnings);
    CHECK(warnings.empty());
    CHECK(defaults.theme == ThemeMode::System);
    CHECK(defaults.font_size == 16.0F);

    const Config config = Config::parse(
        "tema=claro\r\n fuente = Noto Serif \ntamano = 20\nancho_lectura = 800\n"
        "imagenes_remotas = no\ntamano = 500\nmargen = nan\nrara = 1\nsin igual\n",
        warnings);
    CHECK(config.theme == ThemeMode::Light);
    CHECK(config.font == "Noto Serif");
    CHECK(config.font_size == 20.0F);  // the out-of-range value is ignored
    CHECK(config.margin == 24.0F);
    CHECK(config.reading_width == 800.0F);
    CHECK_FALSE(config.remote_images);
    CHECK(warnings.size() == 4);

    CHECK(Config::with_value("# tema = x\ntema = claro\nmargen = 9\n", "tema", "oscuro") ==
          "# tema = x\ntema = oscuro\nmargen = 9\n");
    CHECK(Config::with_value("margen = 9", "tema", "claro") == "margen = 9\ntema = claro\n");
}

TEST_CASE("El autoguardado y la vista dividida se recuerdan", "[files]") {
    std::vector<std::string> warnings;
    CHECK(vellum::app::Config::parse("autoguardado = si", warnings).autosave);
    CHECK_FALSE(vellum::app::Config::parse("", warnings).autosave);
    vellum::app::Session session;
    session.split = true;
    CHECK(vellum::app::Session::parse(session.serialize()).split);
}

TEST_CASE("El hilo de trabajo entrega en orden y termina lo encargado", "[files]") {
    std::atomic<int> woken = 0;
    std::vector<int> delivered;
    std::atomic<int> finished = 0;
    {
        vellum::app::Worker worker([&] { ++woken; });
        for (int i = 0; i < 3; ++i) {
            worker.post([&, i]() -> vellum::app::Worker::Done {
                return [&, i] { delivered.push_back(i); };
            });
        }
        while (woken < 3) {
            std::this_thread::yield();
        }
        CHECK(worker.busy());  // still to be delivered
        worker.deliver();
        CHECK_FALSE(worker.busy());
        CHECK(delivered == std::vector<int>{0, 1, 2});
        worker.post([&]() -> vellum::app::Worker::Done {
            ++finished;
            return {};
        });
    }
    CHECK(finished == 1);
}

#ifdef _WIN32
TEST_CASE("Guardar en Windows conserva los atributos y respeta el solo lectura", "[files]") {
    const Folder dir;
    const std::string path = (dir.path / "año con espacios.md").string();
    REQUIRE(write_atomic(path, "uno", false).empty());
    const std::wstring wide = fs::path(path).wstring();
    REQUIRE(SetFileAttributesW(wide.c_str(), FILE_ATTRIBUTE_HIDDEN) != 0);
    REQUIRE(write_atomic(path, "dos", false).empty());
    CHECK((GetFileAttributesW(wide.c_str()) & FILE_ATTRIBUTE_HIDDEN) != 0);
    std::string error;
    CHECK(read_text(path, error) == "dos");
    CHECK(dir.entries() == 1);

    REQUIRE(SetFileAttributesW(wide.c_str(), FILE_ATTRIBUTE_READONLY) != 0);
    CHECK_FALSE(write_atomic(path, "tres", false).empty());
    CHECK(read_text(path, error) == "dos");
    SetFileAttributesW(wide.c_str(), FILE_ATTRIBUTE_NORMAL);
}
#endif
