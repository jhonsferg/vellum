// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "editor/search.h"

using vellum::editor::find_all;

namespace {
std::string found(const std::string& text, const std::string& query) {
    std::string out;
    for (const auto& r : find_all(text, query)) {
        out += "[" + text.substr(r.start, r.end - r.start) + "]";
    }
    return out;
}
}  // namespace

TEST_CASE("Buscar no distingue mayúsculas ni acentos", "[search]") {
    CHECK(found("Canción CANCION cancion", "canción") == "[Canción][CANCION][cancion]");
    CHECK(found("Árbol árbol", "arbol") == "[Árbol][árbol]");
    CHECK(found("Łódź Šárka", "lodz sarka") == "[Łódź Šárka]");
    CHECK(found("ΑΒΓ Привет", "αβγ") == "[ΑΒΓ]");
    // Combining accent: the match covers it.
    CHECK(found("cafe\xCC\x81 solo", "cafe") == "[cafe\xCC\x81]");
}

TEST_CASE("La eñe no es una ene", "[search]") {
    CHECK(found("año ano", "ano") == "[ano]");
    CHECK(found("año AÑO ano", "año") == "[año][AÑO]");
    CHECK(found("an\xCC\x83o", "año") == "[an\xCC\x83o]");
}

TEST_CASE("Buscar: casos límite", "[search]") {
    CHECK(find_all("abc", "").empty());
    CHECK(find_all("", "a").empty());
    CHECK(find_all("aaaa", "aa").size() == 2);  // no overlap
    CHECK(find_all(std::string(100, 'a'), "a", 10).size() == 10);
    CHECK(found("x 😀 y", "😀") == "[😀]");
    (void)find_all("roto \xE2\x82", "o");  // truncated UTF-8
    (void)find_all("\xFF\xFE\x80", "\x80");
}
