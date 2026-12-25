// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vellum/mdcore.hpp>

using vellum::mdcore::Document;
using vellum::mdcore::NodeView;

namespace {

// Concatenates the text of every VMD_NODE_TEXT descendant of `node`, in order:
// useful to assert on the visible content of a block without tying the test to
// the exact shape of the inline span tree.
std::string flatten_text(const NodeView& node) {
    std::string result;
    if (node.type() == VMD_NODE_TEXT) {
        result.append(node.text());
    }
    for (const NodeView& child : node.children()) {
        result += flatten_text(child);
    }
    return result;
}

}  // namespace

TEST_CASE("vellum::mdcore::Document::parse smoke test", "[mdcore]") {
    REQUIRE_NOTHROW(Document::parse("# hello"));
}

TEST_CASE("vellum::mdcore::Document::parse CommonMark spec cases", "[mdcore]") {
    SECTION("encabezados ATX (# .. ######)") {
        auto doc = Document::parse("# Uno\n## Dos\n###### Seis\n");
        REQUIRE(doc.has_value());

        std::vector<NodeView> headings = doc->root().children();
        REQUIRE(headings.size() == 3);

        CHECK(headings[0].type() == VMD_NODE_HEADING);
        CHECK(headings[0].detail() == 1);
        CHECK(flatten_text(headings[0]) == "Uno");

        CHECK(headings[1].detail() == 2);
        CHECK(flatten_text(headings[1]) == "Dos");

        CHECK(headings[2].detail() == 6);
        CHECK(flatten_text(headings[2]) == "Seis");
    }

    SECTION("párrafo simple") {
        auto doc = Document::parse("Hola mundo.\n");
        REQUIRE(doc.has_value());

        std::vector<NodeView> blocks = doc->root().children();
        REQUIRE(blocks.size() == 1);
        CHECK(blocks[0].type() == VMD_NODE_PARAGRAPH);
        CHECK(flatten_text(blocks[0]) == "Hola mundo.");
    }

    SECTION("énfasis y negrita anidados") {
        auto doc = Document::parse("Esto es *cursiva* y esto **negrita**.\n");
        REQUIRE(doc.has_value());

        NodeView paragraph = doc->root().children().at(0);
        REQUIRE(paragraph.type() == VMD_NODE_PARAGRAPH);
        CHECK(flatten_text(paragraph) == "Esto es cursiva y esto negrita.");

        bool found_emphasis = false;
        bool found_strong = false;
        for (const NodeView& child : paragraph.children()) {
            if (child.type() == VMD_NODE_EMPHASIS) {
                found_emphasis = true;
                CHECK(flatten_text(child) == "cursiva");
            }
            if (child.type() == VMD_NODE_STRONG) {
                found_strong = true;
                CHECK(flatten_text(child) == "negrita");
            }
        }
        CHECK(found_emphasis);
        CHECK(found_strong);
    }

    SECTION("listas no ordenadas") {
        auto doc = Document::parse("- uno\n- dos\n- tres\n");
        REQUIRE(doc.has_value());

        NodeView list = doc->root().children().at(0);
        REQUIRE(list.type() == VMD_NODE_LIST);
        CHECK(list.detail() == 0);  // UL: detail=0

        std::vector<NodeView> items = list.children();
        REQUIRE(items.size() == 3);
        for (const NodeView& item : items) {
            CHECK(item.type() == VMD_NODE_LIST_ITEM);
        }
        CHECK(flatten_text(items[0]) == "uno");
        CHECK(flatten_text(items[2]) == "tres");
    }

    SECTION("listas ordenadas") {
        auto doc = Document::parse("1. primero\n2. segundo\n3. tercero\n");
        REQUIRE(doc.has_value());

        NodeView list = doc->root().children().at(0);
        REQUIRE(list.type() == VMD_NODE_LIST);
        CHECK(list.detail() == 1);  // OL start=1

        std::vector<NodeView> items = list.children();
        REQUIRE(items.size() == 3);
        CHECK(flatten_text(items[0]) == "primero");
        CHECK(flatten_text(items[1]) == "segundo");
        CHECK(flatten_text(items[2]) == "tercero");
    }

    SECTION("listas ordenadas con start personalizado") {
        auto doc = Document::parse("5. quinto\n6. sexto\n");
        REQUIRE(doc.has_value());

        NodeView list = doc->root().children().at(0);
        REQUIRE(list.type() == VMD_NODE_LIST);
        CHECK(list.detail() == 5);  // OL start=5

        std::vector<NodeView> items = list.children();
        REQUIRE(items.size() == 2);
        CHECK(flatten_text(items[0]) == "quinto");
        CHECK(flatten_text(items[1]) == "sexto");
    }

    SECTION("listas con formato inline") {
        auto doc = Document::parse("- **negrita** y *cursiva*\n- `código` en la lista\n");
        REQUIRE(doc.has_value());

        NodeView list = doc->root().children().at(0);
        REQUIRE(list.type() == VMD_NODE_LIST);
        std::vector<NodeView> items = list.children();
        REQUIRE(items.size() == 2);

        // The first item holds STRONG + text + EMPHASIS
        CHECK(flatten_text(items[0]) == "negrita y cursiva");
        CHECK(flatten_text(items[1]) == "código en la lista");
    }

    SECTION("listas anidadas") {
        auto doc = Document::parse("- nivel 1\n  - nivel 2\n    - nivel 3\n");
        REQUIRE(doc.has_value());

        NodeView list = doc->root().children().at(0);
        REQUIRE(list.type() == VMD_NODE_LIST);

        std::vector<NodeView> items = list.children();
        REQUIRE(items.size() == 1);

        // The root item holds TEXT + a nested LIST. flatten_text recurses into
        // everything, so the structure is checked directly.
        bool found_text = false;
        bool found_nested_list = false;
        for (const NodeView& child : items[0].children()) {
            if (child.type() == VMD_NODE_TEXT) {
                found_text = true;
                CHECK(child.text() == "nivel 1");
            }
            if (child.type() == VMD_NODE_LIST) {
                found_nested_list = true;
                std::vector<NodeView> nested_items = child.children();
                REQUIRE(nested_items.size() == 1);

                // The nested item holds TEXT + a nested LIST (level 3).
                bool found_nested_text = false;
                bool found_deep_list = false;
                for (const NodeView& nested_child : nested_items[0].children()) {
                    if (nested_child.type() == VMD_NODE_TEXT) {
                        found_nested_text = true;
                        CHECK(nested_child.text() == "nivel 2");
                    }
                    if (nested_child.type() == VMD_NODE_LIST) {
                        found_deep_list = true;
                        std::vector<NodeView> deep_items = nested_child.children();
                        REQUIRE(deep_items.size() == 1);
                    }
                }
                CHECK(found_nested_text);
                CHECK(found_deep_list);
            }
        }
        CHECK(found_text);
        CHECK(found_nested_list);
    }

    SECTION("bloque de código con lenguaje") {
        auto doc = Document::parse("```c\nint x = 1;\n```\n");
        REQUIRE(doc.has_value());

        NodeView block = doc->root().children().at(0);
        REQUIRE(block.type() == VMD_NODE_CODE_BLOCK);
        CHECK(flatten_text(block) == "int x = 1;\n");
    }

    SECTION("extensiones GFM: tabla") {
        auto doc = Document::parse("| a | b |\n|---|---|\n| 1 | 2 |\n");
        REQUIRE(doc.has_value());

        NodeView table = doc->root().children().at(0);
        REQUIRE(table.type() == VMD_NODE_TABLE);

        std::vector<NodeView> rows = table.children();
        REQUIRE(rows.size() == 2);  // header + one body row
        for (const NodeView& row : rows) {
            CHECK(row.type() == VMD_NODE_TABLE_ROW);
            CHECK(row.children().size() == 2);
            for (const NodeView& cell : row.children()) {
                CHECK(cell.type() == VMD_NODE_TABLE_CELL);
            }
        }
    }

    SECTION("extensiones GFM: strikethrough") {
        auto doc = Document::parse("Esto está ~~tachado~~.\n");
        REQUIRE(doc.has_value());

        NodeView paragraph = doc->root().children().at(0);
        bool found = false;
        for (const NodeView& child : paragraph.children()) {
            if (child.type() == VMD_NODE_STRIKETHROUGH) {
                found = true;
                CHECK(flatten_text(child) == "tachado");
            }
        }
        CHECK(found);
    }

    SECTION("enlaces") {
        auto doc = Document::parse("[texto](https://example.com)\n");
        REQUIRE(doc.has_value());

        NodeView paragraph = doc->root().children().at(0);
        NodeView link = paragraph.children().at(0);
        REQUIRE(link.type() == VMD_NODE_LINK);
        CHECK(link.text() == "https://example.com");
        CHECK(flatten_text(link) == "texto");
    }
}

TEST_CASE("vellum::mdcore::Document::parse table right after a paragraph", "[mdcore]") {
    SECTION("the table interrupts the paragraph, as on GitHub") {
        auto doc = Document::parse("First line.\nSecond line.\n| a | b |\n|---|---|\n| 1 | 2 |\n");
        REQUIRE(doc.has_value());

        const std::vector<NodeView> blocks = doc->root().children();
        REQUIRE(blocks.size() == 2);
        CHECK(blocks[0].type() == VMD_NODE_PARAGRAPH);
        CHECK(flatten_text(blocks[0]).find('|') == std::string::npos);
        CHECK(blocks[1].type() == VMD_NODE_TABLE);
        CHECK(flatten_text(blocks[1]) == "ab12");
    }

    SECTION("a header without pipes stays in the paragraph") {
        auto doc = Document::parse("First line.\nSecond line.\n:--\n");
        REQUIRE(doc.has_value());

        const std::vector<NodeView> blocks = doc->root().children();
        REQUIRE(blocks.size() == 1);
        CHECK(blocks[0].type() == VMD_NODE_PARAGRAPH);
    }
}
