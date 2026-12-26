// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "editor/preprocess.h"

using vellum::editor::code_language;
using vellum::editor::preprocess;
using vellum::editor::preview_source;

namespace {
bool has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}
}  // namespace

TEST_CASE("Sin notas ni metadatos el texto no cambia", "[preprocess]") {
    for (const char* text : {"", "# Hola\n", "a [^x] sin definir", "---\n\ntexto\n\n---\n",
                             "---\nuna frase normal: con dos puntos\n---\n"}) {
        CHECK(preprocess(text) == text);
    }
}

TEST_CASE("Metadatos YAML como bloque de código", "[preprocess]") {
    const std::string out = preprocess("---\ntitle: Uno\ntags: [a]\n---\n# Cuerpo\n");
    CHECK(out == "~~~~yaml\ntitle: Uno\ntags: [a]\n~~~~\n\n# Cuerpo\n");
}

TEST_CASE("Notas al pie", "[preprocess]") {
    const std::string out = preprocess(
        "Uno[^b] y dos[^a], otra vez[^b]. `[^a]` \\[^a]\n\n"
        "```\n[^a]\n```\n\n[^a]: Nota A\n    y sigue\n[^b]: Nota B\n[^z]: sin usar\n");
    CHECK(has(out, "Uno<sup>[\\[1\\]](#fn-1)</sup> y dos<sup>[\\[2\\]](#fn-2)</sup>"));
    CHECK(has(out, "otra vez<sup>[\\[1\\]](#fn-1)</sup>"));
    CHECK(has(out, "`[^a]` \\[^a]"));
    CHECK(has(out, "```\n[^a]\n```"));
    CHECK(has(out, "1. Nota B [↩](#fnref-1)\n2. Nota A y sigue [↩](#fnref-2)\n"));
    CHECK_FALSE(has(out, "sin usar"));
    (void)preprocess("[^");
    (void)preprocess("[^a]:");
    (void)preprocess("---");
}

TEST_CASE("Las fórmulas en varias líneas se juntan", "[preprocess][math]") {
    CHECK(preprocess("$$\na % comentario\n= b\n- c\n$$\n") == "$$ a  = b - c $$\n");
    CHECK(preprocess("```\n$$\na\n$$\n```\n") == "```\n$$\na\n$$\n```\n");
    CHECK(preprocess("$$\nsin cerrar\n") == "$$\nsin cerrar\n");
    CHECK(preprocess("cuesta $$ mucho\n") == "cuesta $$ mucho\n");
}

TEST_CASE("Los ficheros de código o datos se previsualizan como código", "[preprocess]") {
    CHECK(code_language("/a/config.TOML") == "toml");
    CHECK(code_language("C:\\x\\a.yml") == "yaml");
    for (const char* path : {"", "notas.md", "LEEME", "texto.txt", "carpeta.toml/notas"}) {
        CHECK(code_language(path).empty());
    }
    CHECK(preview_source("# x\n", "a.toml") == "```toml\n# x\n```\n");
    CHECK(preview_source("a ```` b", "a.json") == "`````json\na ```` b\n`````\n");
    CHECK(preview_source("# x\n", "a.md") == "# x\n");
}
