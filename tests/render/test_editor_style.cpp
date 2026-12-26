// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#include "app/document_tab.h"
#include "editor/folder_search.h"
#include "editor/format.h"
#include "editor/spelling.h"
#include "editor/table.h"
#include "render/document_renderer.h"
#include "render/live_preview.h"
#include "render/markdown_highlighter.h"
#include "render/paragraph_builder.h"
#include "render/scrolling.h"
#include "render/theme.h"

using namespace vellum;
using render::MarkdownStyle;

namespace {

// One character per byte: the initial of the style that colours it.
std::string painted(std::string_view line, const render::MarkdownState& state = {},
                    bool first = false) {
    std::string out(line.size(), '.');
    size_t done = 0;
    for (const auto& span : render::highlight_markdown(line, state, first)) {
        REQUIRE(span.offset >= done);
        done = span.offset + span.length;
        REQUIRE(done <= line.size());
        const char mark = "-HMBICLUQTOFS"[static_cast<int>(span.style)];
        std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(span.offset), span.length, mark);
    }
    return out;
}

std::string applied(std::string text, const editor::FormatEdit& edit) {
    text.replace(edit.from, edit.to - edit.from, edit.text);
    return text;
}

}  // namespace

TEST_CASE("El editor colorea Markdown por líneas", "[editor]") {
    CHECK(painted("## Título") == std::string(std::string("## Título").size(), 'H'));
    CHECK(painted("- **a** y `b`") == "M.BBBBB...CCC");
    CHECK(painted("[x](u) nombre_de_algo") == "LLLUUU...............");
    CHECK(painted("1. *a*") == "MM.III");

    render::MarkdownState state = render::advance_markdown("```cpp", {}, false);
    CHECK(state.language == "cpp");
    CHECK(painted("int x = 1; // n", state).starts_with("SSS"));
    state = render::advance_markdown("**no es negrita**", state, false);
    CHECK(state.fence == '`');
    CHECK(render::advance_markdown("```", state, false) == render::MarkdownState{});

    state = render::advance_markdown("a <!-- b", {}, false);
    CHECK(painted("c --> d", state) == "OOOOO..");
    CHECK(render::advance_markdown("---", {}, true).front_matter);
    CHECK_FALSE(render::advance_markdown("---", {}, false).front_matter);
}

TEST_CASE("Las órdenes de formato se ponen y se quitan", "[editor]") {
    using editor::LinePrefix;
    CHECK(applied("hola mundo", editor::toggle_wrap("hola mundo", 6, 6, "**")) == "hola **mundo**");
    CHECK(applied("**a**", editor::toggle_wrap("**a**", 2, 3, "**")) == "a");
    CHECK(applied("**a**", editor::toggle_wrap("**a**", 2, 3, "*")) == "***a***");
    CHECK(applied("***a***", editor::toggle_wrap("***a***", 3, 4, "*")) == "**a**");
    CHECK(applied("`a`", editor::toggle_wrap("`a`", 0, 3, "`")) == "a");
    CHECK(applied("", editor::toggle_wrap("", 0, 0, "**")) == "****");

    const std::string two = "uno\ndos\n";
    const auto list = editor::toggle_prefix(two, 0, two.size(), LinePrefix::Bullet);
    CHECK(applied(two, list) == "- uno\n- dos\n");
    CHECK(applied("- uno\n- dos", editor::toggle_prefix("- uno\n- dos", 0, 11,
                                                        LinePrefix::Numbered)) == "1. uno\n2. dos");
    CHECK(applied("- uno", editor::toggle_prefix("- uno", 0, 0, LinePrefix::Bullet)) == "uno");
    CHECK(applied("a", editor::toggle_prefix("a", 1, 1, LinePrefix::Heading)) == "# a");
    CHECK(applied("### a", editor::toggle_prefix("### a", 0, 0, LinePrefix::Heading)) == "a");

    const auto block = editor::insert_block("uno\ndos", 3, 3, "```\n", "x", "\n```");
    CHECK(applied("uno\ndos", block) == "uno\n\n```\nx\n```\n\ndos");
    CHECK(applied("uno\ndos", block).substr(block.anchor, block.cursor - block.anchor) == "x");
    CHECK(applied("", editor::insert_block("", 0, 0, "$$\n", "a", "\n$$")) == "$$\na\n$$\n");

    const auto link = editor::make_link("ver esto", 4, 8);
    CHECK(applied("ver esto", link) == "ver [esto](url)");
    CHECK(applied("ver esto", link).substr(link.anchor, link.cursor - link.anchor) == "url");
}

TEST_CASE("Las muestras se maquetan enteras dentro de la columna", "[render]") {
    const std::filesystem::path folder = std::filesystem::path(VELLUM_FIXTURES_DIR) / "muestras";
    size_t documents = 0;
    for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        if (entry.path().extension() != ".md") {
            continue;
        }
        ++documents;
        std::ifstream file(entry.path());
        std::stringstream source;
        source << file.rdbuf();
        app::DocumentTab tab;
        tab.load(source.str(), entry.path().string());
        for (const float width : {860.0F, 320.0F}) {
            INFO(entry.path().filename().string() << " a " << width);
            render::ParagraphBuilder builder;
            builder.update(*tab.document, render::Theme{}, width, folder.string());
            (void)builder.ensure(0.0F, 100000.0F);
            REQUIRE_FALSE(builder.blocks().empty());
            float bottom = 0.0F;
            for (const auto& block : builder.blocks()) {
                CHECK(block.code_language.find("sin vista") == std::string::npos);
                CHECK(block.indent_x + block.width <= width + 1.0F);
                CHECK(block.top + 0.5F >= bottom);  // no block overlaps the previous one
                bottom = block.top + block.height;
            }
        }
    }
    CHECK(documents >= 6);
}

TEST_CASE("El desplazamiento de las dos mitades se corresponde", "[render]") {
    const std::vector<std::pair<float, float>> pairs{{0, 0}, {100, 400}, {200, 500}};
    CHECK(render::map_position(pairs, 50) == 200.0F);
    CHECK(render::map_position(pairs, 150) == 450.0F);
    CHECK(render::map_position(pairs, 900) == 500.0F);
    CHECK(render::map_position({{0, 0}, {0, 0}}, 10) == 0.0F);
}

TEST_CASE("Las tablas se ordenan y se editan por celdas", "[editor]") {
    using editor::TableOp;
    const std::string table = "antes\n\n|a|importe|\n|---|--:|\n| pera |3|\n";
    const auto run = [](const std::string& text, size_t pos, TableOp op) {
        const auto edit = editor::table_edit(text, pos, op);
        REQUIRE(edit);
        return applied(text, *edit);
    };
    const std::string tidy = run(table, table.find('a', 6), TableOp::Format);
    CHECK(tidy == "antes\n\n| a    | importe |\n|------|--------:|\n| pera |       3 |\n");

    // Tab on the last cell adds a row and leaves the cursor in it.
    const auto next = editor::table_edit(tidy, tidy.find('3'), TableOp::NextCell);
    REQUIRE(next);
    CHECK(applied(tidy, *next).ends_with("|       3 |\n|      |         |\n"));
    CHECK(next->anchor == next->cursor);

    const auto previous = editor::table_edit(tidy, tidy.find('3'), TableOp::PreviousCell);
    REQUIRE(previous);
    CHECK(applied(tidy, *previous).substr(previous->anchor, previous->cursor - previous->anchor) ==
          "pera");

    CHECK(run(tidy, tidy.find("pera"), TableOp::DeleteColumn) ==
          "antes\n\n| importe |\n|--------:|\n|       3 |\n");
    CHECK(run(tidy, tidy.find("pera"), TableOp::DeleteRow) ==
          "antes\n\n| a   | importe |\n|-----|--------:|\n");
    CHECK(run(tidy, tidy.find("pera"), TableOp::AlignCenter).find("|:----:|") != std::string::npos);
    CHECK(run("> |x\\|y|z|\n> |-|-|", 3, TableOp::Format) == "> | x\\|y | z   |\n> |------|-----|");

    CHECK_FALSE(editor::in_table("a | b", 0));
    CHECK_FALSE(editor::in_table("```\n|a|\n|-|\n```", 5));
}

TEST_CASE("La búsqueda recorre los documentos de la carpeta", "[editor]") {
    const std::filesystem::path folder = std::filesystem::path(VELLUM_FIXTURES_DIR) / "muestras";
    editor::FolderIndex index;
    index.load(folder);
    CHECK(index.files() >= 6);
    const auto hits = index.search("ALINEACION");
    REQUIRE_FALSE(hits.empty());
    CHECK(hits.front().path.filename() == "02-tablas.md");
    CHECK(hits.front().snippet.find("Alineación") != std::string::npos);
    CHECK(index.search("x").empty());
}

TEST_CASE("El corrector solo revisa la prosa", "[editor]") {
    const auto words = [](std::string_view line) {
        std::string out;
        for (const auto& word : editor::prose_words(line)) {
            out += std::string(line.substr(word.start, word.end - word.start)) + " ";
        }
        return out;
    };
    CHECK(words("## Un título **fuerte**, ¿sí?") == "Un título fuerte sí ");
    CHECK(words("usa `codigo raro` y $x_{mal}$ <span class=\"no\">") == "usa ");
    CHECK(words("ver [aqui](ruta/a.md) y https://ejemplo.org/pagina o a@b.es") == "ver aqui ");
    CHECK(words("la API de iPhone v2 en archivo.txt, don't") == "la de en don't ");
    CHECK(words("    int sangrado = 1;").empty());
    CHECK(words("    - elemento anidado") == "elemento anidado ");
}

TEST_CASE("El corrector marca faltas y aprende palabras", "[editor]") {
    const auto found = editor::find_dictionaries({VELLUM_DICTIONARIES_DIR});
    const auto dictionary = [&](const char* code) {
        const auto it = std::ranges::find(found, code, &editor::Dictionary::code);
        REQUIRE(it != found.end());
        return *it;
    };
    const auto personal = std::filesystem::temp_directory_path() / "vellum-test-diccionario.txt";
    std::filesystem::remove(personal);
    editor::SpellChecker speller;
    CHECK_FALSE(speller.load({}, personal));
    REQUIRE(speller.load(dictionary("es"), personal));
    CHECK(speller.correct("canción"));
    CHECK(speller.misspelled("una cancion bonita").size() == 1);
    const auto suggested = speller.suggest("cancion");
    CHECK(std::ranges::find(suggested, "canción") != suggested.end());
    CHECK_FALSE(speller.correct("vellumizado"));
    CHECK(speller.add("vellumizado"));
    CHECK(speller.correct("vellumizado"));
    REQUIRE(speller.load(dictionary("en"), personal));
    CHECK(speller.correct("vellumizado"));
    CHECK(speller.correct("don\xE2\x80\x99t"));
    CHECK_FALSE(speller.correct("recieve"));
    std::filesystem::remove(personal);
}

TEST_CASE("Cada idioma incluido reconoce sus palabras", "[editor]") {
    const auto found = editor::find_dictionaries({VELLUM_DICTIONARIES_DIR});
    const std::pair<const char*, const char*> words[] = {
        {"ar", "كتاب"},  {"bn", "বাংলা"},   {"de", "Straße"}, {"en", "house"},
        {"es", "árbol"}, {"fr", "été"},     {"hi", "किताब"},  {"id", "rumah"},
        {"it", "città"}, {"pt", "coração"}, {"ru", "книга"}};
    REQUIRE(found.size() == std::size(words));
    for (size_t i = 0; i < found.size(); ++i) {
        INFO(words[i].first);
        CHECK(found[i].code == words[i].first);
        editor::SpellChecker speller;
        REQUIRE(speller.load(found[i], "no-existe.txt"));
        const std::string word = words[i].second;
        CHECK(editor::prose_words(word).size() == 1);
        CHECK(speller.correct(word));
        CHECK_FALSE(speller.correct(word + word + word));
    }
    // What is written in another alphabet is not marked.
    editor::SpellChecker russian;
    REQUIRE(russian.load(found.back(), "no-existe.txt"));
    CHECK(russian.misspelled("palabras españolas и ошипка").size() == 1);
    // Latin-1: the suggestion comes back as UTF-8.
    editor::SpellChecker german;
    REQUIRE(german.load(found[2], "no-existe.txt"));
    const auto suggested = german.suggest("Straßee");  // Hunspell stops on time: an easy typo
    CHECK(std::ranges::find(suggested, "Straße") != suggested.end());
}

TEST_CASE("La altura de las líneas del editor es la de su maquetación", "[render]") {
    render::DocumentRenderer renderer;
    const render::Theme theme = render::default_theme();
    const auto height = [&](const std::string& text, float width) {
        renderer.invalidate();
        return renderer.edit_content_height(theme, width, text);
    };
    // Around the point where the line wraps, with and without accents. The
    // zero-width space is not visible, but forces a real layout.
    for (const char* unit : {"a", "ñ", "ab ", "─", "字"}) {
        for (size_t count = 1; count < 140; ++count) {
            std::string line;
            for (size_t i = 0; i < count; ++i) {
                line += unit;
            }
            INFO(unit << " x " << count);
            CHECK(height(line, 640.0F) == height(line + "\xE2\x80\x8B", 640.0F));
        }
    }
    // Going to another width and back gives the same as measuring again.
    const std::string text = std::string(100, 'a') + "\ncorta\n" + std::string(200, 'b');
    const float wide = height(text, 1600.0F);
    const float narrow = height(text, 400.0F);
    REQUIRE(narrow > wide);
    CHECK(renderer.edit_content_height(theme, 1600.0F, text) == wide);
    CHECK(renderer.edit_content_height(theme, 400.0F, text) == narrow);
    CHECK(renderer.edit_content_height(theme, 1600.0F, text) == wide);
}

TEST_CASE("La vista en vivo oculta marcas y conserva las posiciones", "[editor][live]") {
    const auto shown = [](std::string_view line, const render::MarkdownState& state = {}) {
        return render::shown_text(line, render::live_line(line, state, false).marks);
    };
    CHECK(shown("## Título") == "Título");
    CHECK(shown("##") == "##");
    CHECK(shown("**a** y *b* y `c`") == "a y b y c");
    CHECK(shown("***a*** ~~b~~ _c_") == "a b c");
    CHECK(shown("**a *b* c** y *d **e** f*") == "a b c y d e f");
    CHECK(shown("ver [la **guía**](https://x.y/z_(1)) ya") == "ver la guía ya");
    CHECK(shown("[uno][ref] y [dos]") == "uno y [dos]");
    CHECK(shown(R"(\*no\* es)") == "*no* es");
    CHECK(shown("![foto](a.png) x") == std::string(render::kLiveObjectMark) + " x");
    CHECK(shown("![sin destino]() x") == "![sin destino]() x");
    CHECK(shown("nombre_de_algo y 2 * 3 * 4") == "nombre_de_algo y 2 * 3 * 4");
    CHECK(shown("**sin cerrar y `a * b`") == "**sin cerrar y a * b");
    CHECK(shown("- uno") == "• uno");
    CHECK(shown("  - [ ] dos") == "  ☐ dos");
    CHECK(shown("> > cita") == "cita");
    CHECK(shown("---").empty());
    CHECK(shown("**a**", render::advance_markdown("```", {}, false)) == "**a**");
    CHECK(shown("| **a** |") == "| **a** |");
    CHECK(render::live_line("---", {}, false, false).rule == false);
    CHECK(render::live_line("> > x", {}, false).quote == 2);
    CHECK(render::live_line("- [x] a", {}, false).box == 3);
    CHECK(render::live_line("- [x] a", {}, false).done);
    CHECK(render::heading_level("### x", {}) == 3);
    CHECK(render::heading_level("#x", {}) == 0);

    const std::string_view line = "a **bc** d";
    const auto marks = render::live_line(line, {}, false).marks;
    CHECK(render::to_shown(4, marks) == 2);   // before "b"
    CHECK(render::to_source(2, marks) == 4);  // inside on opening
    CHECK(render::to_source(4, marks) == 6);  // and on closing

    // Round trip at every position, with replacements too.
    for (const std::string_view text :
         {"a **bc** d", "- [ ] tarea *x*", "> - [a](b) ~~c~~", "***x*** `y` \\_z"}) {
        const auto all = render::live_line(text, {}, false).marks;
        const std::string seen = render::shown_text(text, all);
        for (size_t i = 0; i <= seen.size(); ++i) {
            const size_t source = render::to_source(i, all);
            CHECK(source <= text.size());
            CHECK(render::to_shown(source, all) <= seen.size());
        }
        for (size_t i = 0; i <= text.size(); ++i) {
            CHECK(render::to_shown(i, all) <= seen.size());
        }
    }
    // Pathological input: neither hangs nor overflows.
    (void)shown(std::string(3000, '['));
    (void)shown(std::string(3000, '*') + "a" + std::string(3000, '*'));
}

TEST_CASE("La vista en vivo entiende direcciones entre ángulos y HTML en línea", "[editor][live]") {
    const auto shown = [](std::string_view line) {
        return render::shown_text(line, render::live_line(line, {}, false).marks);
    };
    CHECK(shown("ver <https://x.example/a> y <yo@x.example>") ==
          "ver https://x.example/a y yo@x.example");
    CHECK(shown("<b>uno <i>dos</i></b> <a href=\"u\">tres</a>") == "uno dos tres");
    CHECK(shown("<b><b>dentro</b></b>") == "dentro");
    // Sin pareja, sin efecto conocido o sin cerrar el ángulo: como está escrito.
    for (const std::string_view line :
         {"<b>sin cierre", "<sup>2</sup>", "a < b > c", "<bb>x</bb>", "</b>", "<b"}) {
        CHECK(shown(line) == line);
    }
}

TEST_CASE("La vista en vivo oculta las vallas y entiende bloques en citas y listas",
          "[editor][live]") {
    const auto after = [](std::initializer_list<std::string_view> lines) {
        render::MarkdownState state;
        for (const std::string_view line : lines) {
            state = render::advance_markdown(line, std::move(state), false);
        }
        return state;
    };
    const auto live = [](std::string_view line, const render::MarkdownState& state) {
        return render::live_line(line, state, false);
    };
    const auto shown = [&](std::string_view line, const render::MarkdownState& state) {
        return render::shown_text(line, live(line, state).marks);
    };
    CHECK(shown("```cpp", {}).empty());
    CHECK(live("```cpp", {}).language == "cpp");
    CHECK(shown("**no**", after({"```"})) == "**no**");
    CHECK(shown("```", after({"```"})).empty());

    // En una cita: la marca desaparece también de las líneas de código.
    CHECK(shown("> int x;", after({"> ```cpp"})) == "int x;");
    CHECK(live("> ```", after({"> ```cpp"})).fence);
    CHECK(after({"> ```cpp", "> x", "> ```"}).fence == '\0');
    CHECK(after({"> ```", "fuera"}).fence == '\0');  // la cita terminó

    // En una lista, la valla puede ir sangrada hasta el texto del elemento.
    CHECK(after({"1. uno", "", "       ```"}).fence == '\0');
    CHECK(after({"- uno", "  - dos", "", "    ```sh"}).fence == '`');
    CHECK(after({"- uno", "", "texto", "", "    ```"}).fence == '\0');

    const std::vector<std::string_view> lines{
        "> | a |", "> |---|",        "> | 1 |",      "",       "- uno", "", "    $$x$$", "",
        "- dos",   "    ```mermaid", "    graph TD", "    ```"};
    const auto blocks = render::find_line_blocks(lines);
    const std::vector<render::LineBlock> expected{{0, 2, 0}, {6, 6, 4}, {9, 11, 4}};
    CHECK(blocks == expected);
    CHECK(render::block_source("    $$x$$", {0, 0, 4}) == "$$x$$");
    CHECK(render::block_source(">     a\n>     b", {0, 1, 4}) == "> a\n> b");
}

TEST_CASE("La vista en vivo reconoce imágenes y fórmulas entre texto", "[editor][live]") {
    const std::string_view line = "a ![uno](x.png \"t\") b $x^2$ y [![dos](<y z.png>)](u)";
    const render::LiveLine live = render::live_line(line, {}, false);
    REQUIRE(live.objects.size() == 3);
    CHECK(live.objects[0].text == "x.png");
    CHECK(live.objects[0].alt == "uno");
    CHECK(live.objects[1].text == "x^2");
    CHECK(live.objects[1].formula);
    CHECK(live.objects[2].text == "y z.png");
    const std::string mark(render::kLiveObjectMark);
    CHECK(render::shown_text(line, live.marks) == "a " + mark + " b " + mark + " y " + mark);
    // El cursor no puede quedar dentro de la imagen.
    CHECK(render::to_source(2, live.marks) == 2);
    CHECK(render::to_source(2 + mark.size(), live.marks) == line.find(" b "));
    // Dólares que son dinero.
    for (const std::string_view money : {"cuesta $5 y $10", "de $ 1 a $ 2", "$a$2"}) {
        CHECK(render::live_line(money, {}, false).objects.empty());
    }
}

TEST_CASE("La vista en vivo entiende enlaces e imágenes por referencia e <img>", "[editor][live]") {
    const std::vector<std::string_view> lines = {"[Logo Grande]: img/logo.png \"título\"",
                                                 "[web]: <https://x.example/a>", "```",
                                                 "[no]: dentro-de-codigo", "```"};
    const render::LinkDefinitions links = render::link_definitions(lines);
    REQUIRE(links.size() == 2);
    CHECK(links.at("logo grande") == "img/logo.png");
    CHECK(links.at("web") == "https://x.example/a");

    const std::string_view images = "a ![uno][logo  grande] b ![Logo Grande][] c ![logo grande] d";
    const render::LiveLine live = render::live_line(images, {}, false, true, {&links});
    REQUIRE(live.objects.size() == 3);
    for (const render::LiveObject& object : live.objects) {
        CHECK(object.text == "img/logo.png");
    }
    const auto shown = [&](std::string_view line) {
        return render::shown_text(line, render::live_line(line, {}, false, true, {&links}).marks);
    };
    CHECK(shown("ver [web] y [otra]") == "ver web y [otra]");
    CHECK(shown("[web]: <https://x.example/a>").starts_with("[web]:"));
    CHECK(shown("![uno][nada]") == "![uno][nada]");

    const render::LiveLine html = render::live_line(
        R"(x <img src="p.png" width="40" height='30' alt="p"> y <img alt="sin fuente">)", {},
        false);
    REQUIRE(html.objects.size() == 1);
    CHECK(html.objects[0].text == "p.png");
    CHECK(html.objects[0].width == 40.0F);
    CHECK(html.objects[0].height == 30.0F);
}

TEST_CASE("La vista en vivo lleva el formato de una línea a otra", "[editor][live]") {
    const std::vector<std::string_view> lines = {"una **frase que",
                                                 "sigue** aquí y <b>esto",
                                                 "también</b>.",
                                                 "",
                                                 "- un *elemento",
                                                 "  que sigue*",
                                                 "- otro*",
                                                 "",
                                                 "> cita `con",
                                                 "> código` fin",
                                                 "",
                                                 "![partida",
                                                 "](a.png) suelta*",
                                                 "```",
                                                 "**no",
                                                 "```"};
    const auto spans = render::paragraph_spans(lines, {});
    render::MarkdownState state;
    std::vector<std::string> shown;
    for (size_t i = 0; i < lines.size(); ++i) {
        shown.push_back(render::shown_text(
            lines[i],
            render::live_line(lines[i], state, i == 0, true, {nullptr, spans[i].get()}).marks));
        state = render::advance_markdown(lines[i], state, i == 0);
    }
    CHECK(shown[0] == "una frase que");
    CHECK(shown[1] == "sigue aquí y esto");
    CHECK(shown[2] == "también.");
    CHECK(shown[4] == "\u2022 un elemento");
    CHECK(shown[5] == "  que sigue");
    CHECK(shown[6] == "\u2022 otro*");
    CHECK(shown[8] == "cita con");
    CHECK(shown[9] == "código fin");
    CHECK(shown[11] == "![partida");  // an image cut in two stays as written
    CHECK(shown[12] == "](a.png) suelta*");
    CHECK(spans[14] == nullptr);
}

TEST_CASE("La vista en vivo reconoce el código indentado", "[editor][live]") {
    const std::vector<std::string_view> lines = {"texto",    "    sigue el párrafo",
                                                 "",         "    uno",
                                                 "",         "    dos",
                                                 "",         "fuera",
                                                 "",         "- punto",
                                                 "",         "  del punto",
                                                 "",         "      código del punto",
                                                 "# Título", "\tcon tabulador"};
    const std::vector<bool> code = render::indented_code_lines(lines);
    const std::vector<bool> expected = {false, false, false, true,  true,  true, false, false,
                                        false, false, false, false, false, true, false, true};
    CHECK(code == expected);
}

TEST_CASE("La vista en vivo sabe dónde cuelga el texto de una lista o cita", "[editor][live]") {
    CHECK(render::hanging_prefix("- uno") == 2);
    CHECK(render::hanging_prefix("  12. uno") == 6);
    CHECK(render::hanging_prefix("- [x] uno") == 6);
    CHECK(render::hanging_prefix("> - uno") == 4);
    CHECK(render::hanging_prefix("> cita") == 2);
    CHECK(render::hanging_prefix("texto - no") == 0);
    CHECK(render::hanging_prefix("-no") == 0);
}

TEST_CASE("La vista en vivo agrupa tablas, imágenes, fórmulas y diagramas", "[editor][live]") {
    const std::vector<std::string_view> lines = {
        "| a | b |",   "|---|---|", "| 1 | 2 |", "",           // 0-2 table
        "![x](y.png)", "",                                     // 4 image
        "$$",          "x^2",       "$$",        "$$y$$", "",  // 6-8 and 9 formulas
        "```mermaid",  "graph TD",  "```",       "",           // 11-13 diagram
        "```cpp",      "| no |",    "|---|",     "```",        // code: nothing
        "```dot",      "sin cerrar"};
    const std::vector<render::LineBlock> expected = {{0, 2}, {4, 4}, {6, 8}, {9, 9}, {11, 13}};
    CHECK(render::find_line_blocks(lines) == expected);
}
