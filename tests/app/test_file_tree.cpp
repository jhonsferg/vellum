// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "app/file_tree.h"
#include "app/session.h"

namespace fs = std::filesystem;
using vellum::app::FileTree;

TEST_CASE("El árbol enseña carpetas y Markdown, y despliega a petición", "[files]") {
    const fs::path root = fs::temp_directory_path() / "vellum-test-tree";
    fs::remove_all(root);
    fs::create_directories(root / "docs" / "guia");
    fs::create_directories(root / ".oculta");
    for (const char* file : {"b.md", "A.MD", "foto.png", ".secreto.md", "docs/guia/c.markdown"}) {
        std::ofstream(root / file) << "x";
    }
#ifdef _WIN32
    // A junction loops the same way and needs no privilege, unlike a symlink.
    const std::string junction =
        "mklink /J \"" + (root / "docs" / "bucle").string() + "\" \"" + root.string() + "\" >nul";
    REQUIRE(std::system(junction.c_str()) == 0);
#else
    fs::create_directory_symlink(root, root / "docs" / "bucle");
#endif

    FileTree tree;
    tree.set_root(root.string() + "/");
    const auto names = [&] {
        std::string out;
        for (const auto& row : tree.rows()) {
            out += std::string(row.depth, ' ') + row.name + ";";
        }
        return out;
    };
    CHECK(names() == "..;docs;A.MD;b.md;");
    tree.toggle((root / "docs").string());
    CHECK(names() == "..;docs; bucle; guia;A.MD;b.md;");
    tree.toggle((root / "docs").string());
    tree.reveal((root / "docs" / "guia" / "c.markdown").string());
    CHECK(names() == "..;docs; bucle; guia;  c.markdown;A.MD;b.md;");

    // Outside the root, the root moves.
    tree.reveal((root / "docs" / "x.md").string());
    CHECK(tree.root() == root.string());
    tree.set_root((root / "docs").string());
    tree.reveal((root / "b.md").string());
    CHECK(tree.root() == root.string());

    tree.set_root("/no/existe");
    CHECK(tree.rows().size() == 1);
    fs::remove_all(root);
}

TEST_CASE("La sesión recuerda la pestaña del panel", "[files]") {
    vellum::app::Session session;
    session.files_panel = true;
    CHECK(vellum::app::Session::parse(session.serialize()).files_panel);
    CHECK_FALSE(vellum::app::Session::parse("outline 1\n").files_panel);
}
