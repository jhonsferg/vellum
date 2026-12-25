// SPDX-License-Identifier: MIT
// ```dot blocks: Graphviz reads the graph and it is drawn like the other
// diagrams, with the theme colours.
#include "render/diagram/graph.h"

#ifndef VELLUM_ENABLE_GRAPHVIZ

namespace vellum::render::diagram {
std::optional<Diagram> dot(std::string_view /*source*/, const Theme& /*theme*/) {
    return std::nullopt;
}
}  // namespace vellum::render::diagram

#else

#include <graphviz/cgraph.h>

#include <algorithm>
#include <memory>

namespace vellum::render::diagram {

namespace {

std::string attribute(void* object, const char* name) {
    const char* value = agget(object, const_cast<char*>(name));
    return value != nullptr ? value : "";
}

// "#rrggbb" or the most common names.
std::optional<SkColor> color_of(const std::string& value) {
    if (value.size() >= 7 && value.front() == '#' &&
        value.find_first_not_of("0123456789abcdefABCDEF", 1) == std::string::npos) {
        const auto rgb = static_cast<uint32_t>(std::stoul(value.substr(1, 6), nullptr, 16));
        return SkColor{0xFF000000U | rgb};
    }
    struct Named {
        const char* name;
        SkColor color;
    };
    static constexpr Named kNamed[] = {
        {"black", 0xFF000000},     {"white", 0xFFFFFFFF},     {"red", 0xFFE5534B},
        {"green", 0xFF57AB5A},     {"blue", 0xFF539BF5},      {"yellow", 0xFFE3C94F},
        {"orange", 0xFFE0823D},    {"purple", 0xFF986EE2},    {"gray", 0xFF909399},
        {"grey", 0xFF909399},      {"lightblue", 0xFFADD8E6}, {"lightgreen", 0xFF90EE90},
        {"lightgray", 0xFFD3D3D3}, {"lightgrey", 0xFFD3D3D3}, {"lightyellow", 0xFFFFFFE0},
        {"pink", 0xFFFFC0CB},      {"cyan", 0xFF39C5CF},      {"transparent", 0x00000000}};
    for (const Named& named : kNamed) {
        if (value == named.name) {
            return named.color;
        }
    }
    return std::nullopt;
}

// The line break escapes of DOT: \n, \l and \r.
std::string label_of(std::string text) {
    for (const std::string_view mark : {"\\l", "\\r"}) {
        for (size_t at = text.find(mark); at != std::string::npos; at = text.find(mark, at)) {
            text.replace(at, mark.size(), "\n");
        }
    }
    std::string out = clean_label(text);
    while (out.ends_with('\n')) {
        out.pop_back();
    }
    return out;
}

bool is_cluster(Agraph_t* graph) {
    return std::string_view(agnameof(graph)).starts_with("cluster");
}

// Clusters from the outside in; each node stays in the deepest one that has it.
bool read_clusters(Agraph_t* parent, Graph& graph, int depth) {
    for (Agraph_t* sub = agfstsubg(parent); sub != nullptr; sub = agnxtsubg(sub)) {
        const bool cluster = is_cluster(sub);
        if (depth > 16 || (cluster && graph.clusters.size() >= kMaxClusters)) {
            return false;
        }
        if (cluster) {
            graph.open_cluster(agnameof(sub), label_of(attribute(sub, "label")));
        }
        if (!read_clusters(sub, graph, depth + 1)) {
            return false;
        }
        if (cluster) {
            for (Agnode_t* node = agfstnode(sub); node != nullptr; node = agnxtnode(sub, node)) {
                graph.node(agnameof(node));
                if (graph.nodes.size() > kMaxNodes) {
                    return false;
                }
            }
            graph.close_cluster();
        }
    }
    return true;
}

bool read_node(Agnode_t* source, Graph& graph) {
    const int id = graph.node(agnameof(source));
    Node& node = graph.nodes[static_cast<size_t>(id)];
    char* raw = agget(source, const_cast<char*>("label"));
    const std::string shape = attribute(source, "shape");
    // HTML labels and "record" shapes have their own language.
    if ((raw != nullptr && aghtmlstr(raw) != 0) || shape.find("record") != std::string::npos) {
        return false;
    }
    const std::string label = raw != nullptr ? raw : "\\N";
    node.text = label == "\\N" ? std::string(agnameof(source)) : label_of(label);
    const std::string style = attribute(source, "style");
    node.shape = shape == "box" || shape == "rect" || shape == "rectangle" || shape == "square" ||
                         shape == "plaintext" || shape == "plain" || shape == "none"
                     ? Shape::Rect
                 : shape == "circle" || shape == "doublecircle" ? Shape::Circle
                 : shape == "diamond" || shape == "Mdiamond"    ? Shape::Diamond
                 : shape == "hexagon"                           ? Shape::Hexagon
                 : shape == "cylinder"                          ? Shape::Database
                 : shape == "point"                             ? Shape::Start
                                                                : Shape::Stadium;
    if (node.shape == Shape::Rect && style.find("rounded") != std::string::npos) {
        node.shape = Shape::Round;
    }
    if (node.shape == Shape::Start) {
        node.text.clear();
    }
    node.stroke = color_of(attribute(source, "color"));
    if (style.find("filled") != std::string::npos) {
        node.fill = color_of(attribute(source, "fillcolor"));
        if (!node.fill) {
            node.fill = node.stroke;
        }
    }
    node.color = color_of(attribute(source, "fontcolor"));
    if (node.fill && !node.color) {
        const SkColor c = *node.fill;
        const unsigned light = (SkColorGetR(c) * 3 + SkColorGetG(c) * 6 + SkColorGetB(c)) / 10;
        node.color = light > 140 ? SK_ColorBLACK : SK_ColorWHITE;
    }
    if (shape == "plaintext" || shape == "plain" || shape == "none") {
        node.stroke = SK_ColorTRANSPARENT;
    }
    return true;
}

Edge read_edge(Agedge_t* source, const Graph& graph, bool directed) {
    Edge edge;
    edge.from = graph.ids.at(agnameof(agtail(source)));
    edge.to = graph.ids.at(agnameof(aghead(source)));
    edge.text = label_of(attribute(source, "label"));
    const std::string style = attribute(source, "style");
    edge.dashed = style == "dashed" || style == "dotted";
    edge.thick = style == "bold";
    const std::string dir = attribute(source, "dir");
    const auto marker = [](const std::string& name) {
        return name == "none"                         ? Marker::None
               : name == "empty" || name == "onormal" ? Marker::Triangle
               : name == "diamond"                    ? Marker::FilledDiamond
               : name == "odiamond"                   ? Marker::Diamond
                                                      : Marker::Arrow;
    };
    const bool head = dir == "forward" || dir == "both" || (dir.empty() && directed);
    edge.head = head ? marker(attribute(source, "arrowhead")) : Marker::None;
    edge.tail =
        dir == "back" || dir == "both" ? marker(attribute(source, "arrowtail")) : Marker::None;
    return edge;
}

}  // namespace

std::optional<Diagram> dot(std::string_view source, const Theme& theme) {
    agseterr(AGMAX);  // syntax errors do not go to the console
    const std::string text(source);
    const std::unique_ptr<Agraph_t, int (*)(Agraph_t*)> parsed(agmemread(text.c_str()), agclose);
    if (!parsed) {
        return std::nullopt;
    }
    Agraph_t* root = parsed.get();
    Graph graph;
    const std::string direction = attribute(root, "rankdir");
    if (direction == "LR" || direction == "RL" || direction == "BT") {
        graph.direction = direction;
    }
    graph.title = label_of(attribute(root, "label"));
    if (!read_clusters(root, graph, 0)) {
        return std::nullopt;
    }
    const bool directed = agisdirected(root) != 0;
    for (Agnode_t* node = agfstnode(root); node != nullptr; node = agnxtnode(root, node)) {
        if (!read_node(node, graph) || graph.nodes.size() > kMaxNodes) {
            return std::nullopt;
        }
    }
    for (Agnode_t* node = agfstnode(root); node != nullptr; node = agnxtnode(root, node)) {
        for (Agedge_t* edge = agfstout(root, node); edge != nullptr; edge = agnxtout(root, edge)) {
            graph.edges.push_back(read_edge(edge, graph, directed));
            if (graph.edges.size() > kMaxEdges) {
                return std::nullopt;
            }
        }
    }
    if (graph.nodes.empty()) {
        return std::nullopt;
    }
    return draw_graph(graph, theme);
}

}  // namespace vellum::render::diagram

#endif
