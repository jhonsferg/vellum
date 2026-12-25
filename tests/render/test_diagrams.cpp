// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "app/document_tab.h"
#include "render/diagram/diagram.h"
#include "render/emoji.h"
#include "render/math/math.h"
#include "render/paragraph_builder.h"
#include "render/theme.h"
#include "vellum/mdcore.hpp"

using vellum::render::Theme;
using vellum::render::diagram::build;

namespace {

bool draws(const std::string& source, const char* language = "mermaid") {
    const auto drawn = build(language, source, Theme{});
    return drawn && drawn->picture && drawn->width > 10.0F && drawn->height > 10.0F &&
           drawn->width < 20000.0F && drawn->height < 20000.0F;
}

}  // namespace

TEST_CASE("Se dibujan los diagramas admitidos", "[diagram]") {
    CHECK(draws("graph TD\n A[Start] --> B{Ok?}\n B -->|Yes| C\n B -- No --> D\n D --> B"));
    CHECK(draws("flowchart LR; a & b --> c((x)); c -.-> c; c ==> a; a --- b"));
    CHECK(draws("graph BT\n subgraph uno\n A[\"con ] corchete\"]-->B\n end\n style A fill:#f00"));
    CHECK(draws("stateDiagram-v2\n [*] --> A\n A --> [*] : fin\n state \"Largo\" as B\n A --> B"));
    CHECK(
        draws("sequenceDiagram\n participant A as Ana\n A->>+B: hola\n B-->>-A: adiós\n"
              " loop cada día\n A-xB: x\n end\n Note over A,B: nota\n B->>B: yo"));
    CHECK(draws("pie title P\n \"a\" : 3\n \"b\" : 1"));
    CHECK(
        draws("@startuml\nactor U\nU -> S : get\nS --> U\nnote right of S\n dos\n líneas\n"
              "end note\n== fin ==\n@enduml",
              "plantuml"));
}

TEST_CASE("Lo que no se entiende no se dibuja a medias", "[diagram]") {
    for (const char* source :
         {"gitGraph\n commit", "graph TD\n A -->", "graph TD\n A[sin cerrar --> B",
          "sequenceDiagram\n esto no es nada", "sequenceDiagram\n loop x\n A->>B: y",
          "pie\n \"a\" : -1", "pie\n \"a\" : nan", "pie\n \"a\" : 0", "graph TD", ""}) {
        INFO(source);
        CHECK_FALSE(build("mermaid", source, Theme{}).has_value());
    }
    CHECK_FALSE(build("plantuml", "@startuml\n[Componente]\n@enduml", Theme{}).has_value());
    for (const char* source : {"flowchart TD\n subgraph a\n x-->y", "flowchart TD\n x\n end",
                               "flowchart TD\n subgraph a\n x\n end\n a --> x",
                               "classDiagram\n class A {\n +x", "classDiagram\n A ??? B"}) {
        INFO(source);
        CHECK_FALSE(build("mermaid", source, Theme{}).has_value());
    }
    CHECK_FALSE(build("cpp", "graph TD\n A-->B", Theme{}).has_value());
}

TEST_CASE("Los diagramas hostiles quedan acotados", "[diagram]") {
    std::string chain = "graph TD\n";
    for (int i = 0; i < 1000; ++i) {
        chain += "n" + std::to_string(i) + "-->n" + std::to_string(i + 1) + "\n";
    }
    CHECK_FALSE(build("mermaid", chain, Theme{}).has_value());
    CHECK_FALSE(build("mermaid", "graph TD\n" + std::string(100000, 'a'), Theme{}).has_value());
    // Input truncated at any point must not fail.
    const std::string source =
        "graph LR\n A([x]) -- t --> B{{y}}\n B -.->|z| C[(d)]\n C:::k & A === B\n subgraph g[t]\n "
        "C\n end";
    for (size_t n = 0; n <= source.size(); ++n) {
        (void)build("mermaid", source.substr(0, n), Theme{});
    }
    const std::string line(390, '-');
    (void)build("mermaid", "graph TD\n A " + line, Theme{});
    (void)build("mermaid", "graph TD\n A -- " + std::string(8000, ' ') + "x", Theme{});
    // The worst within the line limit, repeated.
    std::string worst = "sequenceDiagram\n";
    for (int i = 0; i < 38; ++i) {
        worst += "a" + line + ">> b\n";
    }
    (void)build("mermaid", worst, Theme{});
    (void)build("mermaid", "sequenceDiagram\n a" + std::string(8000, ' ') + "->>", Theme{});
}

TEST_CASE("Diagramas y avisos dentro del documento", "[diagram][layout]") {
    vellum::app::DocumentTab tab;
    tab.paragraph_builder.set_lazy(true);
    tab.load(
        "> [!WARNING]\n> Cuidado :fire: `:fire:`\n\n```mermaid\ngraph LR\n A-->B\n```\n\n"
        "```mermaid\ngitGraph\n```\n");
    auto& builder = tab.paragraph_builder;
    builder.update(*tab.document, Theme{}, 800.0F, "");
    (void)builder.ensure(0.0F, 2000.0F);
    const auto& blocks = builder.blocks();
    REQUIRE(blocks.size() == 4);
    CHECK(blocks[0].text == "⚠  Atención");
    CHECK(blocks[1].text == "Cuidado 🔥 :fire:");
    CHECK(blocks[1].quote_colors.front() == Theme{}.alert_colors[3]);
    CHECK(blocks[2].diagram != nullptr);
    CHECK(blocks[2].text == "graph LR\n A-->B\n");  // the code is copied
    CHECK(blocks[3].diagram == nullptr);
    const float height = blocks[2].height;
    builder.update(*tab.document, Theme{}, 90.0F, "");
    (void)builder.ensure(0.0F, 2000.0F);
    CHECK(builder.blocks()[2].height < height);  // shrinks to fit
}

TEST_CASE("Emojis por nombre", "[emoji]") {
    using vellum::render::with_emoji;
    CHECK(with_emoji("a :rocket: b :nope: c :+1:") == "a 🚀 b :nope: c 👍");
    CHECK(with_emoji("10:30:45 :") == "10:30:45 :");
}

TEST_CASE("Grupos, estados compuestos y clases", "[diagram]") {
    CHECK(
        draws("flowchart TB\n subgraph uno [Primero]\n direction LR\n a-->b\n subgraph dos\n c\n"
              " end\n end\n subgraph tres\n d\n end\n b-->d\n c-->d\n uno-->tres\n e-->uno"));
    CHECK(draws("flowchart LR\n subgraph vacio\n end\n a-->vacio"));
    CHECK(draws("stateDiagram-v2\n [*]-->A\n state A {\n [*]-->x\n x-->[*]\n }\n A-->[*]"));
    CHECK(
        draws("classDiagram\n class Animal~T~ {\n <<abstract>>\n +int edad\n +comer() void\n }\n"
              " Animal <|-- Perro\n Perro \"1\" *-- \"4\" Pata : tiene\n Perro ..> Hueso\n"
              " Gato --|> Animal\n Gato : +maullar()"));
    CHECK(draws("@startuml\ninterface I\nclass A {\n -x : int\n}\nI <|.. A\n@enduml", "plantuml"));

    // A cluster takes more room than its loose nodes.
    const auto plain = build("mermaid", "graph TD\n a-->b", Theme{});
    const auto grouped = build("mermaid", "graph TD\n subgraph g\n a-->b\n end", Theme{});
    REQUIRE((plain && grouped));
    CHECK(grouped->width > plain->width);
    CHECK(grouped->height > plain->height);
}

TEST_CASE("Gantt y entidad-relación", "[diagram][gantt][er]") {
    const auto theme = vellum::render::default_theme();
    const auto draws = [&](const std::string& source) {
        return vellum::render::diagram::build("mermaid", source, theme).has_value();
    };
    CHECK(
        draws("gantt\ntitle Plan\ndateFormat YYYY-MM-DD\nsection Uno\n"
              "A :done, a1, 2026-01-05, 3d\nB :crit, after a1, 1w\nC :2d\n"
              "Hito :milestone, 2026-02-01, 0d\nD :d1, 2026-01-05, 2026-01-09\n"));
    CHECK_FALSE(draws("gantt\nA :after nada, 2d\n"));
    CHECK_FALSE(draws("gantt\nA :2d\n"));                      // no start date
    CHECK_FALSE(draws("gantt\nA :2026-02-30, 2d\n"));          // impossible date
    CHECK_FALSE(draws("gantt\nA :2026-01-05, 2026-01-01\n"));  // ends before it starts
    CHECK_FALSE(draws("gantt\nA :2026-01-01, 9999w\n"));       // out of scale
    CHECK_FALSE(draws("gantt\nexcludes weekends\nA :2026-01-05, 2d\n"));
    CHECK_FALSE(draws("gantt\n"));

    CHECK(
        draws("erDiagram\nCLIENTE ||--o{ PEDIDO : hace\nPEDIDO }|..|{ LINEA-PEDIDO : \"tiene\"\n"
              "CLIENTE {\n string nombre PK \"clave\"\n int edad\n string dni PK, FK\n}\n"));
    CHECK_FALSE(draws("erDiagram\nA ||--o{\n"));
    CHECK_FALSE(draws("erDiagram\nA {\n roto\n}\n"));
    CHECK_FALSE(draws("erDiagram\nA {\n"));
    CHECK_FALSE(draws("erDiagram\n"));
}

TEST_CASE("Fórmulas LaTeX", "[math]") {
    const auto make = [](const char* tex, bool display = false) {
        return vellum::render::math::build(tex, 18.0F, 0xFFFFFFFF, display, 800.0F);
    };
    const auto simple = make("x^2");
    REQUIRE(simple);
    CHECK(simple->width > 10.0F);
    CHECK(simple->baseline > 0.0F);
    CHECK(simple->baseline <= simple->height);
    const auto big = make(R"(\sum_{i=0}^{n} \frac{1}{\sqrt{i}})", true);
    REQUIRE(big);
    CHECK(big->height > simple->height * 1.5F);
    CHECK(make(R"(\begin{pmatrix}a&b\\c&d\end{pmatrix})"));
    // Hostile input: it neither hangs nor breaks.
    CHECK_FALSE(make(R"(\newcommand{\a}{\a}\a)"));
    CHECK_FALSE(make(std::string(5000, 'x').c_str()));
    CHECK_FALSE(make(R"(\rule{100000000cm}{100000000cm})"));
    (void)make((std::string(1500, '{') + "x" + std::string(1500, '}')).c_str());
    (void)make(R"({\multicolumn{2}{c}{x}} & {\multirow{2}{*}{y}} \\ \hline)");
    CHECK_FALSE(make(""));
}

TEST_CASE("Estilos y grupos de un diagrama de flujo", "[diagram]") {
    const Theme theme;
    // Linked clusters, style classes and an unreadable colour.
    CHECK(build("mermaid",
                "flowchart TB\n subgraph uno\n a-->b\n end\n subgraph dos\n c:::rojo\n end\n"
                " uno-->dos\n b-->c\n classDef rojo fill:#f00,stroke:#900\n"
                " classDef default color:#zzz\n style a fill:#abc\n class b,c rojo;\n",
                theme));
    CHECK(build("mermaid", "flowchart LR\n subgraph s\n direction TB\n a-->b\n end\n b-->c\n",
                theme));
    CHECK(build("mermaid", "flowchart TD\n a-->a\n a-->b\n b-->a\n a-->|x|b\n", theme));
}

TEST_CASE("Un diagrama sin cambios no se recalcula", "[diagram]") {
    Theme theme;
    const char* source = "flowchart LR\n a-->b\n";
    const auto first = build("mermaid", source, theme);
    theme.margin_x += 10.0F;
    CHECK(build("mermaid", source, theme)->picture.get() == first->picture.get());
    theme.text_color = 0xFF123456;
    CHECK(build("mermaid", source, theme)->picture.get() != first->picture.get());
}

TEST_CASE("Actividad y paquetes de PlantUML", "[diagram]") {
    const Theme theme;
    const auto draws = [&](const char* source) {
        return build("plantuml", source, theme).has_value();
    };
    CHECK(
        draws("@startuml\ntitle T\nstart\n:una\nlarga;\nif (a?) then (sí)\n:b;\n"
              "elseif (c?) then (sí)\nstop\nelse (no)\nendif\nwhile (d?) is (sí)\n:e;\n"
              "endwhile (no)\nrepeat\n:f;\nrepeat while (g?) is (sí) not (no)\nfork\n:h;\n"
              "fork again\n:i;\nend fork\npartition \"P\" {\n-> x;\n:j;\n}\nstop\n@enduml"));
    CHECK(
        draws("package \"Uno\" {\n class A\n}\npackage dos {\n class B\n}\nA --> B\n"
              "uno ..> dos\n"));
    // Unclosed blocks, spare closers or unsupported syntax: shown as code.
    CHECK_FALSE(draws("start\nif (a) then\n:b;\n"));
    CHECK_FALSE(draws("start\nendif\n"));
    CHECK_FALSE(draws("start\n|carril|\n:a;\n"));
    CHECK_FALSE(draws("start\n:sin cerrar\n"));
    CHECK_FALSE(draws("start\nrepeat\nrepeat while (x)\n"));
    CHECK_FALSE(draws("package p {\n class A\n"));
}

TEST_CASE("Identificadores con acentos", "[diagram]") {
    const Theme theme;
    const std::pair<const char*, const char*> sources[] = {
        {"mermaid", "classDiagram\n class Pestaña\n Añadir <|-- Pestaña"},
        {"plantuml", "package Núcleo {\n class Árbol\n}\nÁrbol : raíz\n"},
        {"mermaid", "flowchart LR\n Inicio-->Operación"},
        {"mermaid", "stateDiagram-v2\n Edición --> Revisión"},
        {"mermaid", "sequenceDiagram\n José->>María: hola"},
        {"mermaid", "erDiagram\n AÑO ||--o{ DÍA : tiene"},
    };
    for (const auto& [language, source] : sources) {
        INFO(source);
        CHECK(build(language, source, theme).has_value());
    }
}

TEST_CASE("La anidación desmedida no agota la pila", "[parser]") {
    std::string lists;
    for (int i = 0; i < 2000; ++i) {
        lists += std::string(static_cast<size_t>(i) * 2, ' ') + "- x\n";
    }
    std::string spans(20000, '*');
    for (const std::string& source :
         {std::string(100000, '>') + " fin\n", lists, spans + "x" + spans + "\n",
          std::string(20000, '[') + "x" + std::string(20000, ']') + "(u)\n"}) {
        const auto document = vellum::mdcore::Document::parse(source);
        REQUIRE(document);
        vellum::render::ParagraphBuilder builder;
        const Theme theme;
        builder.build(*document, theme, 800.0F);
        CHECK(!builder.blocks().empty());
    }
}

TEST_CASE("Grafos DOT, mapas mentales y notas de estados", "[diagrams]") {
    const auto theme = vellum::render::default_theme();
    const auto draws = [&](const char* language, const std::string& source) {
        return vellum::render::diagram::build(language, source, theme).has_value();
    };
    CHECK(draws("dot",
                "digraph { rankdir=LR; a [shape=box, style=filled, fillcolor=\"#326ce5\"];"
                " subgraph cluster_x { label=\"Grupo\"; b; c } a -> b [label=\"va\"];"
                " b -> c [style=dashed, dir=both] }"));
    CHECK(draws("graphviz", "graph { a -- b -- c }"));
    // What is not understood stays as code.
    CHECK_FALSE(draws("dot", "digraph { a -> "));
    CHECK_FALSE(draws("dot", "no es un grafo"));
    CHECK_FALSE(draws("dot", "digraph { a [shape=record, label=\"{x|y}\"] }"));
    CHECK_FALSE(draws("dot", "digraph { a [label=<<b>x</b>>] }"));
    CHECK(draws("dot", "digraph { a -> b }"));  // still works after an error

    CHECK(draws("mermaid",
                "mindmap\n  root((etcd))\n    Consistencia\n      Raft\n"
                "    Seguridad\n      ::icon(fa fa-lock)\n      TLS (mutuo)\n"));
    CHECK_FALSE(draws("mermaid", "mindmap\nuna\notra\n"));
    CHECK(draws("mermaid",
                "stateDiagram-v2\n [*] --> A\n note right of A\n  dos\n  líneas\n"
                " end note\n note left of A : corta\n"));
    CHECK_FALSE(draws("mermaid", "stateDiagram-v2\n note right of A\n sin fin\n"));
    CHECK(draws("mermaid", "graph LR\n B[(etcd)<br/>almacén] <--> A[(datos)]\n"));
}
