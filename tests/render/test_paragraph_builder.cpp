// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <cstdio>
#include <fstream>
#include <vellum/mdcore.hpp>

#include "app/document_tab.h"
#include "render/document_renderer.h"
#include "render/paragraph_builder.h"
#include "render/syntax_highlighter.h"
#include "render/theme.h"
#include "render/tree_sitter_highlighter.h"
#include "ui/chrome.h"

using vellum::render::create_highlighter;
using vellum::render::SelectionInfo;
using vellum::render::SyntaxHighlighter;
using vellum::render::SyntaxTokenType;
using vellum::render::TreeSitterHighlighter;

TEST_CASE("harness de tests de render funciona", "[render]") { REQUIRE(1 + 1 == 2); }

// ─── SyntaxHighlighter: language detection ───────────────────────

TEST_CASE("SyntaxHighlighter::is_supported_language", "[render][syntax]") {
    CHECK(SyntaxHighlighter::is_supported_language("c"));
    CHECK(SyntaxHighlighter::is_supported_language("C"));
    CHECK(SyntaxHighlighter::is_supported_language("cpp"));
    CHECK(SyntaxHighlighter::is_supported_language("C++"));
    CHECK(SyntaxHighlighter::is_supported_language("python"));
    CHECK(SyntaxHighlighter::is_supported_language("PY"));
    CHECK(SyntaxHighlighter::is_supported_language("rust"));
    CHECK(SyntaxHighlighter::is_supported_language("rs"));
    CHECK(SyntaxHighlighter::is_supported_language("javascript"));
    CHECK(SyntaxHighlighter::is_supported_language("js"));
    CHECK(SyntaxHighlighter::is_supported_language("typescript"));
    CHECK(SyntaxHighlighter::is_supported_language("ts"));
    CHECK(SyntaxHighlighter::is_supported_language("go"));
    CHECK(SyntaxHighlighter::is_supported_language("java"));
    CHECK(SyntaxHighlighter::is_supported_language("bash"));
    CHECK(SyntaxHighlighter::is_supported_language("sh"));
    CHECK(SyntaxHighlighter::is_supported_language("json"));
    CHECK(SyntaxHighlighter::is_supported_language("lua"));

    CHECK_FALSE(SyntaxHighlighter::is_supported_language("brainfuck"));
    CHECK_FALSE(SyntaxHighlighter::is_supported_language(""));
}

// ─── SyntaxHighlighter: basic tokens ─────────────────────────────

TEST_CASE("SyntaxHighlighter genera tokens para C", "[render][syntax]") {
    SyntaxHighlighter hl;

    SECTION("keywords") {
        auto tokens = hl.highlight("if for while return", "c");
        REQUIRE_FALSE(tokens.empty());

        bool found_keyword = false;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::Keyword) {
                found_keyword = true;
                break;
            }
        }
        CHECK(found_keyword);
    }

    SECTION("strings") {
        auto tokens = hl.highlight(R"(char* s = "hello";)", "c");
        REQUIRE_FALSE(tokens.empty());

        bool found_string = false;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::String) {
                found_string = true;
                CHECK(tok.length > 0);
                break;
            }
        }
        CHECK(found_string);
    }

    SECTION("comentarios de linea") {
        auto tokens = hl.highlight("// esto es un comentario", "c");
        REQUIRE_FALSE(tokens.empty());

        bool found_comment = false;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::Comment) {
                found_comment = true;
                break;
            }
        }
        CHECK(found_comment);
    }

    SECTION("comentarios de bloque") {
        auto tokens = hl.highlight("/* comentario\n   multilínea */", "c");
        REQUIRE_FALSE(tokens.empty());

        bool found_comment = false;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::Comment) {
                found_comment = true;
                break;
            }
        }
        CHECK(found_comment);
    }

    SECTION("numeros") {
        auto tokens = hl.highlight("42 0xFF 3.14 1e10", "c");
        REQUIRE_FALSE(tokens.empty());

        size_t number_count = 0;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::Number) {
                ++number_count;
            }
        }
        CHECK(number_count >= 4);
    }

    SECTION("funciones") {
        auto tokens = hl.highlight("printf(\"hola\");", "c");
        REQUIRE_FALSE(tokens.empty());

        bool found_function = false;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::Function) {
                found_function = true;
                break;
            }
        }
        CHECK(found_function);
    }

    SECTION("texto plano sin lenguaje") {
        auto tokens = hl.highlight("hello world", "unknown_lang");
        REQUIRE_FALSE(tokens.empty());
        // All tokens must be Plain (no keywords, no highlighting).
        for (const auto& tok : tokens) {
            CHECK(tok.type == SyntaxTokenType::Plain);
        }
    }
}

TEST_CASE("SyntaxHighlighter tokens cubren todo el texto", "[render][syntax]") {
    SyntaxHighlighter hl;
    std::string code = "int x = 42;\n// comment\nprintf(\"hello\");\n";
    auto tokens = hl.highlight(code, "c");

    REQUIRE_FALSE(tokens.empty());

    // Check that the tokens cover the whole text without gaps or overlaps.
    size_t pos = 0;
    for (const auto& tok : tokens) {
        CHECK(tok.offset == pos);
        CHECK(tok.offset + tok.length <= code.size());
        pos = tok.offset + tok.length;
    }
    CHECK(pos == code.size());
}

TEST_CASE("SyntaxHighlighter maneja texto vacio", "[render][syntax]") {
    SyntaxHighlighter hl;
    auto tokens = hl.highlight("", "c");
    CHECK(tokens.empty());
}

TEST_CASE("SyntaxHighlighter Python", "[render][syntax]") {
    SyntaxHighlighter hl;

    SECTION("keywords de Python") {
        auto tokens = hl.highlight("def class if else return import", "python");
        REQUIRE_FALSE(tokens.empty());

        size_t kw_count = 0;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::Keyword) {
                ++kw_count;
            }
        }
        CHECK(kw_count >= 5);
    }

    SECTION("comentarios con #") {
        auto tokens = hl.highlight("# comentario python", "python");
        REQUIRE_FALSE(tokens.empty());

        bool found = false;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::Comment) {
                found = true;
                break;
            }
        }
        CHECK(found);
    }
}

TEST_CASE("SyntaxHighlighter Rust", "[render][syntax]") {
    SyntaxHighlighter hl;

    SECTION("keywords de Rust") {
        auto tokens = hl.highlight("fn let mut struct enum impl trait", "rust");
        REQUIRE_FALSE(tokens.empty());

        size_t kw_count = 0;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::Keyword) {
                ++kw_count;
            }
        }
        CHECK(kw_count >= 6);
    }

    SECTION("strings en Rust") {
        auto tokens = hl.highlight(R"(let s = "hello";)", "rust");
        REQUIRE_FALSE(tokens.empty());

        bool found = false;
        for (const auto& tok : tokens) {
            if (tok.type == SyntaxTokenType::String) {
                found = true;
                break;
            }
        }
        CHECK(found);
    }
}

// ─── TreeSitterHighlighter ────────────────────────────────────────
//
// With VELLUM_USE_TREE_SITTER=OFF (the default), TreeSitterHighlighter delegates
// to the manual scanning of SyntaxHighlighter, so these assertions hold for both
// build configurations.

TEST_CASE("TreeSitterHighlighter genera tokens que cubren todo el texto", "[render][syntax]") {
    TreeSitterHighlighter hl;
    std::string code = "int x = 42;\n// comment\n";
    auto tokens = hl.highlight(code, "c");

    REQUIRE_FALSE(tokens.empty());

    size_t pos = 0;
    for (const auto& tok : tokens) {
        CHECK(tok.offset == pos);
        CHECK(tok.offset + tok.length <= code.size());
        pos = tok.offset + tok.length;
    }
    CHECK(pos == code.size());
}

TEST_CASE("create_highlighter devuelve un highlighter funcional", "[render][syntax]") {
    std::unique_ptr<SyntaxHighlighter> hl = create_highlighter();
    REQUIRE(hl != nullptr);

    auto tokens = hl->highlight("if (x) { return 1; }", "c");
    REQUIRE_FALSE(tokens.empty());

    bool found_keyword = false;
    for (const auto& tok : tokens) {
        if (tok.type == SyntaxTokenType::Keyword) {
            found_keyword = true;
            break;
        }
    }
    CHECK(found_keyword);
}

// ─── ParagraphBuilder: code blocks with syntax highlighting ──────

TEST_CASE("ParagraphBuilder genera bloques para listas", "[render][list]") {
    vellum::render::Theme theme;
    vellum::render::ParagraphBuilder builder;

    SECTION("lista no ordenada genera bloques por item") {
        auto doc = vellum::mdcore::Document::parse("- uno\n- dos\n- tres\n");
        REQUIRE(doc.has_value());

        builder.build(*doc, theme, 800.0F);
        const auto& blocks = builder.blocks();
        REQUIRE(blocks.size() == 3);
        for (size_t i = 0; i < blocks.size(); ++i) {
            CHECK(blocks[i].type == VMD_NODE_LIST_ITEM);
            CHECK(blocks[i].paragraph != nullptr);
        }
    }

    SECTION("lista ordenada genera bloques con marcador numerico") {
        auto doc = vellum::mdcore::Document::parse("1. primero\n2. segundo\n");
        REQUIRE(doc.has_value());

        builder.build(*doc, theme, 800.0F);
        const auto& blocks = builder.blocks();
        REQUIRE(blocks.size() == 2);
        for (size_t i = 0; i < blocks.size(); ++i) {
            CHECK(blocks[i].type == VMD_NODE_LIST_ITEM);
        }
    }
}

TEST_CASE("ParagraphBuilder calcula altura total correctamente con listas", "[render][list]") {
    vellum::render::Theme theme;
    vellum::render::ParagraphBuilder builder;

    auto doc = vellum::mdcore::Document::parse("- uno\n- dos\n- tres\n");
    REQUIRE(doc.has_value());

    builder.build(*doc, theme, 800.0F);

    float height = vellum::render::DocumentRenderer::total_content_height(builder);
    CHECK(height > 0.0F);
}

TEST_CASE("ParagraphBuilder code block con syntax highlighting", "[render][syntax]") {
    vellum::render::Theme theme;
    vellum::render::ParagraphBuilder builder;

    SECTION("bloque de codigo con lenguaje genera un paragraph") {
        auto doc = vellum::mdcore::Document::parse("```c\nint x = 42;\n```\n");
        REQUIRE(doc.has_value());

        builder.build(*doc, theme, 800.0F);
        const auto& blocks = builder.blocks();

        REQUIRE(blocks.size() == 1);
        CHECK(blocks[0].type == VMD_NODE_CODE_BLOCK);
        CHECK(blocks[0].paragraph != nullptr);
    }

    SECTION("bloque sin lenguaje genera un paragraph") {
        auto doc = vellum::mdcore::Document::parse("```\nplain code\n```\n");
        REQUIRE(doc.has_value());

        builder.build(*doc, theme, 800.0F);
        const auto& blocks = builder.blocks();

        REQUIRE(blocks.size() == 1);
        CHECK(blocks[0].type == VMD_NODE_CODE_BLOCK);
        CHECK(blocks[0].paragraph != nullptr);
    }
}

// ─── ParagraphBlock.text and LinkRange ────────────────────────────

TEST_CASE("ParagraphBlock.text se pobla desde el AST", "[render][selection]") {
    vellum::render::Theme theme;
    vellum::render::ParagraphBuilder builder;

    SECTION("parrafo simple") {
        auto doc = vellum::mdcore::Document::parse("Hello world\n");
        REQUIRE(doc.has_value());

        builder.build(*doc, theme, 800.0F);
        const auto& blocks = builder.blocks();

        REQUIRE(blocks.size() == 1);
        CHECK(blocks[0].text == "Hello world");
    }

    SECTION("heading") {
        auto doc = vellum::mdcore::Document::parse("# Title\n");
        REQUIRE(doc.has_value());

        builder.build(*doc, theme, 800.0F);
        const auto& blocks = builder.blocks();

        REQUIRE(blocks.size() == 1);
        CHECK(blocks[0].text == "Title");
    }

    SECTION("code block") {
        auto doc = vellum::mdcore::Document::parse("```c\nint x;\n```\n");
        REQUIRE(doc.has_value());

        builder.build(*doc, theme, 800.0F);
        const auto& blocks = builder.blocks();

        REQUIRE(blocks.size() == 1);
        CHECK(blocks[0].text == "int x;\n");
    }

    SECTION("list items") {
        auto doc = vellum::mdcore::Document::parse("- alpha\n- beta\n");
        REQUIRE(doc.has_value());

        builder.build(*doc, theme, 800.0F);
        const auto& blocks = builder.blocks();

        // One block per item; the marker is drawn separately.
        REQUIRE(blocks.size() == 2);
        CHECK(blocks[0].text == "alpha");
        CHECK(blocks[1].text == "beta");
    }
}

TEST_CASE("LinkRange se registra para enlaces", "[render][selection]") {
    vellum::render::Theme theme;
    vellum::render::ParagraphBuilder builder;

    auto doc = vellum::mdcore::Document::parse("[click here](https://example.com)\n");
    REQUIRE(doc.has_value());

    builder.build(*doc, theme, 800.0F);
    const auto& blocks = builder.blocks();

    REQUIRE(blocks.size() == 1);
    REQUIRE_FALSE(blocks[0].links.empty());

    const auto& link = blocks[0].links[0];
    CHECK(link.url == "https://example.com");
    CHECK(link.glyph_start < link.glyph_end);
}

TEST_CASE("SelectionInfo default state", "[render][selection]") {
    SelectionInfo sel;
    CHECK_FALSE(sel.active);
    CHECK(sel.start_block == -1);
    CHECK(sel.end_block == -1);
    CHECK(sel.start_glyph == 0);
    CHECK(sel.end_glyph == 0);
}

TEST_CASE("ParagraphBuilder text para code block con syntax", "[render][sidebar]") {
    vellum::render::Theme theme;
    vellum::render::ParagraphBuilder builder;

    auto doc = vellum::mdcore::Document::parse("```python\ndef foo():\n    pass\n```\n");
    REQUIRE(doc.has_value());

    builder.build(*doc, theme, 800.0F);
    const auto& blocks = builder.blocks();

    REQUIRE(blocks.size() == 1);
    CHECK(blocks[0].type == VMD_NODE_CODE_BLOCK);
    CHECK(blocks[0].text.find("def foo") != std::string::npos);
}

TEST_CASE("Chrome solo pide redibujar si cambia la pestaña resaltada") {
    using Hit = vellum::ui::Chrome::TabHit;
    vellum::ui::Chrome chrome;

    CHECK_FALSE(chrome.set_hover_tab({}));
    CHECK(chrome.set_hover_tab({Hit::Part::Tab, 3}));
    CHECK_FALSE(chrome.set_hover_tab({Hit::Part::Tab, 3}));
    CHECK(chrome.set_hover_tab({Hit::Part::Close, 3}));
    // With nothing drawn yet there is nowhere to click.
    CHECK(chrome.hit_test_tabs(20.0F, 45.0F).part == Hit::Part::None);
}

TEST_CASE("Chrome update_view_mode_label alterna entre Editor y Preview") {
    vellum::ui::Chrome chrome;

    // Check that toggle_view_mode switches correctly.
    CHECK(chrome.view_mode() == vellum::ui::ViewMode::Preview);
    chrome.toggle_view_mode();
    CHECK(chrome.view_mode() == vellum::ui::ViewMode::Edit);
    chrome.toggle_view_mode();
    CHECK(chrome.view_mode() == vellum::ui::ViewMode::Preview);
}

TEST_CASE("DocumentTab display_name muestra asterisco cuando dirty") {
    vellum::app::DocumentTab tab;
    tab.file_path = "/home/user/test.md";
    tab.dirty = false;
    CHECK(tab.display_name() == "test.md");

    tab.dirty = true;
    CHECK(tab.display_name() == "* test.md");

    tab.dirty = false;
    tab.file_path.clear();
    CHECK(tab.display_name() == "Sin título");
}

// ─── Markdown elements and regressions ───────────────────────────

namespace {

vellum::render::ParagraphBuilder build_markdown(const char* source) {
    vellum::render::ParagraphBuilder builder;
    const vellum::render::Theme theme;
    auto doc = vellum::mdcore::Document::parse(source);
    REQUIRE(doc.has_value());
    builder.build(*doc, theme, 800.0F);
    return builder;
}

}  // namespace

TEST_CASE("El lenguaje del bloque de código sale de la etiqueta", "[render][code]") {
    const auto builder = build_markdown("```python\nimport os\n```\n");
    REQUIRE(builder.blocks().size() == 1);
    CHECK(builder.blocks()[0].code_language == "python");
    CHECK(builder.blocks()[0].text == "import os\n");
}

TEST_CASE("Entidades, HTML y casillas de tareas", "[render][elements]") {
    using vellum::render::ListMarker;
    const auto builder = build_markdown(
        "&amp; &copy; &#233; &#x41;\n\n- [x] hecho\n- [ ] pendiente\n\n"
        "<!-- oculto -->\n\n<p>visible<br>segunda</p>\n\na <kbd>Ctrl</kbd><br/>b\n");
    const auto& blocks = builder.blocks();
    REQUIRE(blocks.size() == 5);
    CHECK(blocks[0].text == "& © é A");
    CHECK(blocks[1].marker == ListMarker::TaskDone);
    CHECK(blocks[2].marker == ListMarker::TaskOpen);
    CHECK(blocks[3].text == "visible\nsegunda");
    CHECK(blocks[4].text == "a Ctrl\nb");
}

TEST_CASE("Bloques anidados en listas y citas", "[render][elements]") {
    const auto builder = build_markdown("0. cero\n\n   ```c\n   int x;\n   ```\n\n> > - dentro\n");
    const auto& blocks = builder.blocks();
    REQUIRE(blocks.size() == 3);
    CHECK(blocks[0].list_ordered);
    CHECK(blocks[1].type == VMD_NODE_CODE_BLOCK);
    CHECK(blocks[1].indent_x > 0.0F);
    CHECK(blocks[2].quote_bars.size() == 2);
}

TEST_CASE("La tabla ocupa altura y los bloques no se solapan", "[render][layout]") {
    const auto builder =
        build_markdown("# A\n\n| a | b |\n|---|---|\n| [x](u) | 2 |\n\n---\n\nfin\n");
    const auto& blocks = builder.blocks();
    REQUIRE(blocks.size() == 4);
    for (size_t i = 1; i < blocks.size(); ++i) {
        CHECK(blocks[i].top >= blocks[i - 1].top + blocks[i - 1].height);
    }
    CHECK(blocks[1].height > 40.0F);
    CHECK(builder.content_height() > blocks.back().top + blocks.back().height);
}

TEST_CASE("La selección copia UTF-8 íntegro en ambos sentidos", "[render][selection]") {
    using vellum::render::DocumentRenderer;
    const auto builder = build_markdown("año 🚀 útil\n\nfin\n");
    // "año 🚀" is 6 UTF-16 units.
    CHECK(DocumentRenderer::selected_text(builder, {true, 0, 0, 0, 6}) == "año 🚀");
    CHECK(DocumentRenderer::selected_text(builder, {true, 1, 3, 0, 4}) == "🚀 útil\nfin");
}

TEST_CASE("Los encabezados se localizan por su slug", "[render][links]") {
    const auto builder = build_markdown("# Uno\n\n## Código en línea\n");
    CHECK(builder.find_heading("código-en-línea") == 1);
    CHECK(builder.find_heading("no-existe") == -1);
}

TEST_CASE("DocumentTab edita por caracteres UTF-8 y reparsea", "[app][tab]") {
    vellum::app::DocumentTab tab;
    tab.load("añ\r\n");
    CHECK(tab.text_buffer.content() == "añ\n");

    tab.move_cursor(3, false);
    tab.delete_backward();
    CHECK(tab.text_buffer.content() == "a\n");
    CHECK(tab.dirty);
    tab.undo();
    CHECK(tab.text_buffer.content() == "añ\n");

    tab.move_cursor(0, false);
    tab.insert_text("# ");
    tab.reparse();
    CHECK(tab.document->root().children().at(0).type() == VMD_NODE_HEADING);
}

TEST_CASE("DocumentTab::save escribe el buffer", "[app][tab]") {
    const std::string path = "vellum_tab_save_test.md";
    vellum::app::DocumentTab tab;
    tab.load("uno", path);
    tab.move_cursor(3, false);
    tab.insert_text(" dos");
    REQUIRE(tab.save());
    CHECK_FALSE(tab.dirty);
    std::ifstream in(path);
    std::string line;
    std::getline(in, line);
    CHECK(line == "uno dos");
    std::remove(path.c_str());
}
