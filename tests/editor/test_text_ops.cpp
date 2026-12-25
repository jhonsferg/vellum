// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "editor/text_ops.h"

using namespace vellum::editor;

namespace {
// Applies Enter at the end of `text`.
std::string enter(std::string text) {
    const Edit edit = newline_at(text, text.size());
    return text.replace(edit.range.start, edit.range.end - edit.range.start, edit.text);
}
std::string word(const std::string& text, size_t pos) {
    const Range r = word_at(text, pos);
    return text.substr(r.start, r.end - r.start);
}
}  // namespace

TEST_CASE("Movimiento por palabras", "[text_ops]") {
    const std::string text = "uno, canción\ndos";
    CHECK(word_right(text, 0) == 3);
    CHECK(word_right(text, 3) == 4);
    CHECK(word_right(text, 4) == 13);   // skips the space and the word
    CHECK(word_right(text, 13) == 14);  // the line break, on its own
    CHECK(word_left(text, text.size()) == 14);
    CHECK(word_left(text, 14) == 13);
    CHECK(word_left(text, 13) == 5);
    CHECK(word_left(text, 0) == 0);
    CHECK(word_right(text, text.size()) == text.size());
    CHECK(word("¿qué? «sí»", 2) == "qué");
    CHECK(word("uno dos", 3) == "uno");  // right at the end
    CHECK(word("uno dos", 7) == "dos");
    CHECK(word("a\n\nb", 2).empty());
    CHECK(word("", 0).empty());
}

TEST_CASE("Intro continúa listas y citas", "[text_ops]") {
    CHECK(enter("- uno") == "- uno\n- ");
    CHECK(enter("  * uno") == "  * uno\n  * ");
    CHECK(enter("9. nueve") == "9. nueve\n10. ");
    CHECK(enter("1) a") == "1) a\n2) ");
    CHECK(enter("- [x] hecho") == "- [x] hecho\n- [ ] ");
    CHECK(enter("> cita") == "> cita\n> ");
    CHECK(enter("> - en cita") == "> - en cita\n> - ");
    CHECK(enter("texto") == "texto\n");
    CHECK(enter("-sin espacio") == "-sin espacio\n");
    CHECK(enter("- uno\n- ") == "- uno\n");  // empty: the list ends
    CHECK(enter("> ") == "");
    CHECK(enter("```\n- código") == "```\n- código\n");
    CHECK(enter("```\nx\n```\n- a") == "```\nx\n```\n- a\n- ");
    // With the cursor inside the marker, an ordinary line break.
    CHECK(newline_at("- uno", 1).text == "\n");
}

TEST_CASE("Sangrar y quitar sangría", "[text_ops]") {
    const std::string text = "a\nb\n\nc\n";
    Edit edit = indent_lines(text, 0, 6, false);
    CHECK(edit.text == "    a\n    b\n\n    c");
    CHECK(edit.range == Range{0, 6});
    CHECK(indent_lines(text, 0, 2, false).range == Range{0, 1});  // does not touch "b"
    CHECK(indent_lines("      a\n\tb\n  c", 0, 14, true).text == "  a\nb\nc");
    CHECK(indent_lines("a", 0, 0, true).text == "a");
    CHECK(indent_lines("", 0, 0, false).text.empty());
}
