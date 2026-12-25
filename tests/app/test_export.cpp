// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "app/export.h"

namespace fs = std::filesystem;

namespace {

fs::path folder() {
    const fs::path dir = fs::temp_directory_path() / "vellum-test-export";
    fs::create_directories(dir);
    return dir;
}

std::string exported(const std::string& markdown, const char* name, bool remote = false) {
    const fs::path out = folder() / name;
    REQUIRE(vellum::app::export_document(markdown, folder().string(), "T <x>", out.string(), remote)
                .empty());
    std::ifstream in(out, std::ios::binary);
    std::ostringstream bytes;
    bytes << in.rdbuf();
    return bytes.str();
}

size_t count(const std::string& text, const std::string& what) {
    size_t found = 0;
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at + 1)) {
        ++found;
    }
    return found;
}

size_t pages(const std::string& pdf) { return count(pdf, "/Type /Page\n"); }

}  // namespace

TEST_CASE("El PDF pagina los documentos largos", "[export]") {
    const std::string one =
        exported("# Hola\n\n[web](https://example.org) [abajo](#hola)\n", "a.pdf");
    CHECK(one.starts_with("%PDF"));
    CHECK(pages(one) == 1);
    CHECK(one.find("https://example.org") != std::string::npos);

    std::string longer;
    for (int i = 0; i < 80; ++i) {
        longer +=
            "## Sección\n\nUn párrafo.\n\n```\ncódigo\nmás\n```\n\n| a | b |\n|---|---|\n| 1 | 2 "
            "|\n\n";
    }
    CHECK(pages(exported(longer, "b.pdf")) > 5);
    // A diagram taller than the page goes whole on one.
    std::string tall = "```mermaid\nflowchart TD\n";
    for (int i = 0; i < 60; ++i) {
        tall += " n" + std::to_string(i) + "-->n" + std::to_string(i + 1) + "\n";
    }
    CHECK(pages(exported(tall + "```\n", "c.pdf")) == 1);
    CHECK(pages(exported("", "d.pdf")) == 1);
}

TEST_CASE("El HTML es autocontenido", "[export]") {
    const std::string page = exported(
        "# Mi Título\n\n# Mi Título\n\n> [!NOTE]\n> ojo :rocket: `:rocket:`\n\n"
        "$x^2$\n\n```mermaid\nflowchart LR\n a-->b\n```\n",
        "a.html");
    CHECK(page.find("<title>T &lt;x&gt;</title>") != std::string::npos);
    CHECK(page.find("id=\"mi-título\"") != std::string::npos);
    CHECK(page.find("id=\"mi-título-1\"") != std::string::npos);
    CHECK(page.find("class=\"alert note\"") != std::string::npos);
    CHECK(page.find("<code>:rocket:</code>") != std::string::npos);
    CHECK(count(page, "<svg") == 2);
    CHECK(page.find("language-mermaid") == std::string::npos);
}

TEST_CASE("El HTML no filtra ficheros ni ejecuta nada", "[export]") {
    std::ofstream(folder() / "secreto.txt") << "clave privada";
    std::ofstream(folder() / "punto.png", std::ios::binary) << "\x89PNG\r\n\x1a\nxxxx";
    const std::string page = exported(
        "![a](secreto.txt) ![b](punto.png) ![c](../../../../etc/passwd) "
        "![d](https://x.example/i.png)\n\n"
        "<script>alert(1)</script>\n\n<META http-equiv=refresh "
        "content=\"0;url=https://x.example\">\n",
        "b.html");
    CHECK(page.find("Y2xhdmUgcHJpdmFkYQ") == std::string::npos);
    CHECK(page.find("cm9vdDp4") == std::string::npos);
    CHECK(page.find("data:image/png;base64,") != std::string::npos);
    CHECK(page.find("https://x.example/i.png") == std::string::npos);  // remote ones off
    CHECK(page.find("default-src 'none'") != std::string::npos);
    CHECK(count(page, "<meta") + count(page, "<META") == 4);  // only ours
    CHECK(exported("![d](https://x.example/i.png)\n", "c.html", true).find("x.example/i.png") !=
          std::string::npos);
}
