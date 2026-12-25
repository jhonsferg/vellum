// SPDX-License-Identifier: MIT
// Parsing of class diagrams (Mermaid and PlantUML).
#include <regex>

#include "render/diagram/graph.h"

namespace vellum::render::diagram {

namespace {

constexpr size_t kMaxMembers = 40;

// "List~int~" -> "List<int>"
std::string generics(std::string text) {
    bool opening = true;
    for (char& c : text) {
        if (c == '~') {
            c = opening ? '<' : '>';
            opening = !opening;
        }
    }
    return text;
}

Node& class_node(Graph& graph, const std::string& id) {
    Node& node = graph.nodes[static_cast<size_t>(graph.node(id))];
    if (node.shape != Shape::Class) {
        node.shape = Shape::Class;
        node.text = generics(id);
    }
    return node;
}

bool add_member(Node& node, const std::string& raw) {
    const std::string member = generics(trim(raw));
    if (member.empty() || member == "--" || member == "..") {
        return true;
    }
    if (member.starts_with("<<") && member.ends_with(">>")) {
        node.stereotype = "«" + member.substr(2, member.size() - 4) + "»";
        return true;
    }
    auto& list = member.find('(') != std::string::npos ? node.methods : node.attributes;
    list.push_back(member);
    return list.size() <= kMaxMembers;
}

Marker marker_of(const std::string& end) {
    if (end == "<|" || end == "|>") {
        return Marker::Triangle;
    }
    if (end == "*") {
        return Marker::FilledDiamond;
    }
    if (end == "o") {
        return Marker::Diamond;
    }
    return end.empty() ? Marker::None : Marker::Arrow;
}

}  // namespace

std::optional<Diagram> class_diagram(const std::vector<std::string>& lines, const Theme& theme) {
    static const std::regex relation(
        R"re(^([^\s"'{}()\[\]:;<>|*.,#=+\-/\\!?]+)\s*(?:"([^"]*)"\s*)?(<\||\*|o|<)?(--|\.\.)(\|>|\*|o|>)?\s*(?:"([^"]*)"\s*)?([^\s"'{}()\[\]:;<>|*.,#=+\-/\\!?]+)\s*(?::\s*(.*))?$)re");
    static const std::regex declaration(
        R"(^(class|interface|enum|abstract class|abstract)\s+([^\s"'{}()\[\]:;<>|*.,#=+\-/\\!?]+)\s*(<<\w+>>)?\s*(\{(?:\s*([^{}]*?)\s*\})?)?$)");
    static const std::regex member(R"(^([^\s"'{}()\[\]:;<>|*.,#=+\-/\\!?]+)\s*:\s*(.+)$)");
    static const std::regex annotation(R"(^<<(\w+)>>\s+([^\s"'{}()\[\]:;<>|*.,#=+\-/\\!?]+)$)");

    static const std::regex package(
        R"re(^(?:package|namespace) (?:"([^"]+)"|([^\s"{}<>#]+))(?: as ([^\s"{}<>#]+))?(?: ?<<\w+>>)?(?: #\w+)? ?\{$)re");

    Graph graph;
    std::string open;  // class whose body is being read
    for (const std::string& line : lines) {
        std::smatch match;
        const std::string word = line.substr(0, line.find(' '));
        if (!open.empty()) {
            if (line == "}") {
                open.clear();
            } else if (!add_member(class_node(graph, open), line)) {
                return std::nullopt;
            }
        } else if (word == "classDiagram" || word == "@startuml" || word == "@enduml" ||
                   word == "skinparam" || word == "hide" || word == "style" || word == "classDef") {
            continue;
        } else if (word == "title") {
            graph.title = clean_label(std::string_view(line).substr(word.size()));
        } else if (std::regex_match(line, match, package)) {
            if (graph.clusters.size() >= kMaxClusters) {
                return std::nullopt;
            }
            const std::string title = match[1].matched ? match[1].str() : match[2].str();
            graph.open_cluster(match[3].matched ? match[3].str() : title, title);
        } else if (line == "}") {
            if (!graph.close_cluster()) {
                return std::nullopt;
            }
        } else if (word == "direction") {
            graph.direction = trim(std::string_view(line).substr(word.size()));
        } else if (std::regex_match(line, match, declaration)) {
            Node& node = class_node(graph, match[2]);
            if (match[1] == "interface" || match[1] == "enum") {
                node.stereotype = "«" + match[1].str() + "»";
            } else if (match[1] != "class") {
                node.stereotype = "«abstract»";
            }
            if (match[3].matched) {
                add_member(node, match[3]);
            }
            // Body on the same line ("{ +m() }") or continuing below ("{").
            if (match[5].length() > 0 && !add_member(node, match[5])) {
                return std::nullopt;
            }
            if (match[4].str() == "{") {
                open = match[2];
            }
        } else if (std::regex_match(line, match, annotation)) {
            class_node(graph, match[2]).stereotype = "«" + match[1].str() + "»";
        } else if (std::regex_match(line, match, relation)) {
            class_node(graph, match[1]);
            class_node(graph, match[7]);
            Edge edge;
            edge.from = graph.node(match[1]);
            edge.to = graph.node(match[7]);
            edge.tail = marker_of(match[3]);
            edge.head = marker_of(match[5]);
            edge.dashed = match[4] == "..";
            edge.from_text = match[2];
            edge.to_text = match[6];
            edge.text = clean_label(match[8].str());
            // The parent or the whole goes on top: "Child --|> Parent" is reversed.
            const bool upward = edge.tail == Marker::None &&
                                (edge.head == Marker::Triangle || edge.head == Marker::Diamond ||
                                 edge.head == Marker::FilledDiamond);
            if (upward) {
                std::swap(edge.from, edge.to);
                std::swap(edge.head, edge.tail);
                std::swap(edge.from_text, edge.to_text);
            }
            graph.edges.push_back(std::move(edge));
        } else if (std::regex_match(line, match, member)) {
            if (!add_member(class_node(graph, match[1]), match[2])) {
                return std::nullopt;
            }
        } else {
            return std::nullopt;
        }
        if (graph.nodes.size() > kMaxNodes || graph.edges.size() > kMaxEdges) {
            return std::nullopt;
        }
    }
    if (!open.empty() || graph.open >= 0) {
        return std::nullopt;
    }
    return draw_graph(graph, theme);
}

}  // namespace vellum::render::diagram
