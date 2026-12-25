// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "editor/outline.h"

using vellum::editor::outline;

TEST_CASE("Índice del texto fuente", "[outline]") {
    const std::string text =
        "# Uno\n\ntexto # no\n```sh\n# comentario\n```\n~~~~\n~~~\n# dentro\n~~~~\n"
        "    # indentado\n  ## Dos ##\n#sin espacio\n####### siete\n### C#\n#\n";
    const auto found = outline(text);
    REQUIRE(found.size() == 3);
    CHECK(found[0].title == "Uno");
    CHECK(found[0].level == 1);
    CHECK(found[1].title == "Dos");
    CHECK(found[1].level == 2);
    CHECK(text.substr(found[1].offset, 4) == "  ##");
    CHECK(found[2].title == "C#");
}
