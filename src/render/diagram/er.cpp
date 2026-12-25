// SPDX-License-Identifier: MIT
// Mermaid entity-relationship diagrams, drawn with the class boxes.
#include <regex>

#include "render/diagram/graph.h"

namespace vellum::render::diagram {

namespace {

constexpr size_t kMaxAttributes = 40;

Node& entity(Graph& graph, const std::string& id) {
    Node& node = graph.nodes[static_cast<size_t>(graph.node(id))];
    node.shape = Shape::Class;
    return node;
}

// "||", "|o", "}o", "}|" and their mirrors.
std::string cardinality(const std::string& mark) {
    const bool many = mark.find_first_of("{}") != std::string::npos;
    const bool optional = mark.find('o') != std::string::npos;
    if (many) {
        return optional ? "0..*" : "1..*";
    }
    return optional ? "0..1" : "1";
}

}  // namespace

std::optional<Diagram> er(const std::vector<std::string>& lines, const Theme& theme) {
    static const std::regex relation(
        R"re(^([^\s"'{}()\[\]:;<>|*.,#=+/\\!?]+) (\|o|\|\||\}o|\}\|)(--|\.\.)(o\||\|\||o\{|\|\{) ([^\s"'{}()\[\]:;<>|*.,#=+/\\!?]+) ?: ?(.*)$)re");
    static const std::regex declaration(R"(^([^\s"'{}()\[\]:;<>|*.,#=+/\\!?]+) ?(\{ ?\}?)?$)");
    static const std::regex attribute(
        R"re(^([^\s"{}]+) ([^\s"{}]+)( (?:PK|FK|UK)(?:, ?(?:PK|FK|UK))*)?( "[^"]*")?$)re");

    Graph graph;
    std::string open;  // entity whose body is being read
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        std::smatch match;
        if (!open.empty()) {
            if (line == "}") {
                open.clear();
            } else if (std::regex_match(line, match, attribute)) {
                Node& node = entity(graph, open);
                node.attributes.push_back(match[1].str() + " " + match[2].str() + match[3].str());
                if (node.attributes.size() > kMaxAttributes) {
                    return std::nullopt;
                }
            } else {
                return std::nullopt;
            }
        } else if (std::regex_match(line, match, relation)) {
            Edge edge;
            entity(graph, match[1]);
            entity(graph, match[5]);
            edge.from = graph.node(match[1]);
            edge.to = graph.node(match[5]);
            edge.head = Marker::None;
            edge.dashed = match[3] == "..";
            edge.from_text = cardinality(match[2]);
            edge.to_text = cardinality(match[4]);
            edge.text = clean_label(match[6].str());
            graph.edges.push_back(std::move(edge));
        } else if (std::regex_match(line, match, declaration)) {
            entity(graph, match[1]);
            if (match[2].str() == "{") {
                open = match[1];
            }
        } else {
            return std::nullopt;
        }
        if (graph.nodes.size() > kMaxNodes || graph.edges.size() > kMaxEdges) {
            return std::nullopt;
        }
    }
    if (!open.empty() || graph.nodes.empty()) {
        return std::nullopt;
    }
    return draw_graph(graph, theme);
}

}  // namespace vellum::render::diagram
