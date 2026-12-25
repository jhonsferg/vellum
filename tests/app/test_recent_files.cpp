// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <filesystem>
#include <fstream>

#include "app/recent_files.h"
#include "platform/paths.h"

using vellum::app::RecentFiles;

namespace {

// Creates a temporary directory for tests.
std::string make_test_dir() {
    auto path = std::filesystem::temp_directory_path() /
                ("vellum_test_recent_" + std::to_string(vellum::platform::process_id()));
    std::error_code ec;
    std::filesystem::create_directories(path, ec);
    return path.string();
}

void cleanup_test_dir(const std::string& dir) {
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
}

}  // namespace

TEST_CASE("RecentFiles empieza vacío", "[recent]") {
    std::string test_dir = make_test_dir();
    RecentFiles recent;
    recent.load(test_dir);

    CHECK(recent.empty());
    CHECK(recent.size() == 0);

    cleanup_test_dir(test_dir);
}

TEST_CASE("RecentFiles::add inserta y deduplica", "[recent]") {
    std::string test_dir = make_test_dir();
    RecentFiles recent;

    recent.add("/home/user/doc1.md");
    recent.add("/home/user/doc2.md");
    recent.add("/home/user/doc3.md");

    REQUIRE(recent.size() == 3);
    CHECK(recent.paths()[0] == "/home/user/doc3.md");
    CHECK(recent.paths()[1] == "/home/user/doc2.md");
    CHECK(recent.paths()[2] == "/home/user/doc1.md");

    // Reopen doc1: it must move to the front.
    recent.add("/home/user/doc1.md");
    REQUIRE(recent.size() == 3);
    CHECK(recent.paths()[0] == "/home/user/doc1.md");
    CHECK(recent.paths()[1] == "/home/user/doc3.md");
    CHECK(recent.paths()[2] == "/home/user/doc2.md");

    cleanup_test_dir(test_dir);
}

TEST_CASE("RecentFiles respeta el límite de 10", "[recent]") {
    std::string test_dir = make_test_dir();
    RecentFiles recent;

    for (int i = 0; i < 15; ++i) {
        recent.add("/home/user/doc" + std::to_string(i) + ".md");
    }

    CHECK(recent.size() == 10);
    // The most recent are the last ones added (14, 13, ..., 5).
    CHECK(recent.paths()[0] == "/home/user/doc14.md");
    CHECK(recent.paths()[9] == "/home/user/doc5.md");

    cleanup_test_dir(test_dir);
}

TEST_CASE("RecentFiles::remove elimina una ruta", "[recent]") {
    std::string test_dir = make_test_dir();
    RecentFiles recent;

    recent.add("/home/user/doc1.md");
    recent.add("/home/user/doc2.md");
    recent.remove("/home/user/doc1.md");

    REQUIRE(recent.size() == 1);
    CHECK(recent.paths()[0] == "/home/user/doc2.md");

    cleanup_test_dir(test_dir);
}

TEST_CASE("RecentFiles persiste y carga correctamente", "[recent]") {
    std::string test_dir = make_test_dir();

    {
        RecentFiles recent;
        recent.add("/home/user/doc1.md");
        recent.add("/home/user/doc2.md");
        REQUIRE(recent.save(test_dir));
    }

    {
        RecentFiles loaded;
        loaded.load(test_dir);
        REQUIRE(loaded.size() == 2);
        CHECK(loaded.paths()[0] == "/home/user/doc2.md");
        CHECK(loaded.paths()[1] == "/home/user/doc1.md");
    }

    cleanup_test_dir(test_dir);
}

TEST_CASE("RecentFiles::config_path genera la ruta correcta", "[recent]") {
    CHECK(RecentFiles::config_path("/home/user/.config/vellum") ==
          "/home/user/.config/vellum/recent_files.txt");
}
