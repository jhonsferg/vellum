// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <string>

#include "text_buffer.h"

// Expected API of TextBuffer: insert(pos, text), erase(pos, count) and
// content(). If the real signature differs, adjust these tests together with
// text_buffer.h in the same change.

TEST_CASE("TextBuffer empieza vacío", "[editor]") {
    vellum::editor::TextBuffer buffer;
    REQUIRE(buffer.content().empty());
}

TEST_CASE("TextBuffer::insert añade texto en la posición dada", "[editor]") {
    vellum::editor::TextBuffer buffer;
    buffer.insert(0, "hola");
    REQUIRE(buffer.content() == "hola");

    buffer.insert(4, " mundo");
    REQUIRE(buffer.content() == "hola mundo");

    buffer.insert(5, "gran ");
    REQUIRE(buffer.content() == "hola gran mundo");
}

TEST_CASE("TextBuffer::erase elimina el rango indicado", "[editor]") {
    vellum::editor::TextBuffer buffer;
    buffer.insert(0, "hola mundo");

    buffer.erase(4, 6);  // removes " mundo"
    REQUIRE(buffer.content() == "hola");
}

TEST_CASE(
    "TextBuffer gap buffer: muchas inserciones secuenciales en la misma posición son eficientes",
    "[editor]") {
    vellum::editor::TextBuffer buffer;
    constexpr int kCount = 20000;

    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < kCount; ++i) {
        buffer.insert(0, "x");
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;

    REQUIRE(buffer.size() == static_cast<size_t>(kCount));
    REQUIRE(buffer.content() == std::string(kCount, 'x'));
    // With a buffer that is O(n) per edit this would take seconds; with the gap
    // buffer (amortised O(1) per insertion near the same position) it must finish
    // almost at once.
    REQUIRE(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count() < 1000);
}

TEST_CASE("TextBuffer gap buffer: desplazar el hueco entre ediciones lejanas conserva el contenido",
          "[editor]") {
    vellum::editor::TextBuffer buffer;
    buffer.insert(0, "0123456789");

    // Alternates edits at opposite ends to force the gap to move back and forth.
    buffer.insert(10, "END");
    buffer.insert(0, "START");
    buffer.erase(5, 2);  // "START0123456789END" -> remove "01" -> "START23456789END"
    buffer.insert(buffer.size(), "!");

    REQUIRE(buffer.content() == "START23456789END!");
    REQUIRE(buffer.size() == buffer.content().size());
}

// ─── UndoStack ───────────────────────────────────────────────────

#include "cursor.h"
#include "undo_stack.h"

TEST_CASE("UndoStack undo after insert", "[editor][undo]") {
    vellum::editor::TextBuffer buf;
    vellum::editor::Cursor cur;
    vellum::editor::UndoStack undo;

    undo.record_insert(0, "hola");
    buf.insert(0, "hola");
    cur.position = 4;

    REQUIRE(buf.content() == "hola");
    REQUIRE(undo.can_undo());
    REQUIRE_FALSE(undo.can_redo());

    undo.undo(buf, cur);
    REQUIRE(buf.content().empty());
    REQUIRE(cur.position == 0);
    REQUIRE_FALSE(undo.can_undo());
    REQUIRE(undo.can_redo());
}

TEST_CASE("UndoStack undo after delete", "[editor][undo]") {
    vellum::editor::TextBuffer buf;
    vellum::editor::Cursor cur;
    vellum::editor::UndoStack undo;

    buf.insert(0, "hola mundo");
    cur.position = 10;

    // Remove "mundo" (position 5, length 5).
    undo.record_delete(5, "mundo");
    buf.erase(5, 5);
    cur.position = 5;

    REQUIRE(buf.content() == "hola ");

    undo.undo(buf, cur);
    REQUIRE(buf.content() == "hola mundo");
    REQUIRE(cur.position == 10);
}

TEST_CASE("UndoStack redo re-applies action", "[editor][undo]") {
    vellum::editor::TextBuffer buf;
    vellum::editor::Cursor cur;
    vellum::editor::UndoStack undo;

    undo.record_insert(0, "abc");
    buf.insert(0, "abc");
    cur.position = 3;

    undo.undo(buf, cur);
    REQUIRE(buf.content().empty());

    undo.redo(buf, cur);
    REQUIRE(buf.content() == "abc");
    REQUIRE(cur.position == 3);
}

TEST_CASE("UndoStack new edit clears redo", "[editor][undo]") {
    vellum::editor::TextBuffer buf;
    vellum::editor::Cursor cur;
    vellum::editor::UndoStack undo;

    undo.record_insert(0, "a");
    buf.insert(0, "a");
    cur.position = 1;

    undo.undo(buf, cur);
    REQUIRE(undo.can_redo());

    // A new edit clears the redo stack.
    undo.record_insert(0, "b");
    buf.insert(0, "b");
    cur.position = 1;

    REQUIRE_FALSE(undo.can_redo());
    REQUIRE(buf.content() == "b");
}

TEST_CASE("UndoStack multi-step undo/redo", "[editor][undo]") {
    vellum::editor::TextBuffer buf;
    vellum::editor::Cursor cur;
    vellum::editor::UndoStack undo;

    // Simulate typing "hola"
    for (char c : std::string("hola")) {
        std::string s(1, c);
        undo.record_insert(cur.position, s);
        buf.insert(cur.position, s);
        ++cur.position;
    }
    REQUIRE(buf.content() == "hola");

    // Undo 2 steps.
    undo.undo(buf, cur);
    undo.undo(buf, cur);
    REQUIRE(buf.content() == "ho");

    // Redo 1 step.
    undo.redo(buf, cur);
    REQUIRE(buf.content() == "hol");
}

TEST_CASE("UndoStack clear resets both stacks", "[editor][undo]") {
    vellum::editor::TextBuffer buf;
    vellum::editor::Cursor cur;
    vellum::editor::UndoStack undo;

    undo.record_insert(0, "x");
    buf.insert(0, "x");
    cur.position = 1;

    undo.undo(buf, cur);
    REQUIRE(undo.can_redo());

    undo.clear();
    REQUIRE_FALSE(undo.can_undo());
    REQUIRE_FALSE(undo.can_redo());
}

TEST_CASE("UndoStack can_undo / can_redo defaults", "[editor][undo]") {
    vellum::editor::UndoStack undo;
    REQUIRE_FALSE(undo.can_undo());
    REQUIRE_FALSE(undo.can_redo());
}

TEST_CASE("UndoStack undo on empty stack is no-op", "[editor][undo]") {
    vellum::editor::TextBuffer buf;
    vellum::editor::Cursor cur;
    vellum::editor::UndoStack undo;

    REQUIRE_FALSE(undo.undo(buf, cur));
    REQUIRE(buf.content().empty());
}

TEST_CASE("UndoStack redo on empty stack is no-op", "[editor][undo]") {
    vellum::editor::TextBuffer buf;
    vellum::editor::Cursor cur;
    vellum::editor::UndoStack undo;

    REQUIRE_FALSE(undo.redo(buf, cur));
    REQUIRE(buf.content().empty());
}
