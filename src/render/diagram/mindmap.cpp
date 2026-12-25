// SPDX-License-Identifier: MIT
// Mermaid mind maps: a tree read from the indentation.
#include <utility>

#include "render/diagram/graph.h"

namespace vellum::render::diagram {

namespace {

// "id((text))", "(text)", "[text]", "{{text}}" or the bare text.
void read_shape(const std::string& item, Node& node) {
    struct Wrap {
        std::string_view open;
        std::string_view close;
        Shape shape;
    };
    static constexpr Wrap kWraps[] = {
        {"((", "))", Shape::Circle}, {"{{", "}}", Shape::Hexagon}, {"))", "((", Shape::Round},
        {")", "(", Shape::Round},    {"(", ")", Shape::Round},     {"[", "]", Shape::Rect},
    };
    node.text = clean_label(item);
    node.shape = Shape::Stadium;
    for (const Wrap& wrap : kWraps) {
        const size_t open = item.find(wrap.open);
        // Only an identifier without spaces may precede the parenthesis.
        if (open == std::string::npos || item.find(' ') < open || !item.ends_with(wrap.close) ||
            item.size() < open + wrap.open.size() + wrap.close.size()) {
            continue;
        }
        node.text = clean_label(std::string_view(item).substr(
            open + wrap.open.size(), item.size() - open - wrap.open.size() - wrap.close.size()));
        node.shape = wrap.shape;
        return;
    }
}

}  // namespace

std::optional<Diagram> mindmap(std::string_view source, const Theme& theme) {
    Graph graph;
    graph.direction = "LR";
    std::vector<std::pair<size_t, int>> parents;  // indentation and node
    size_t branches = 0;
    std::vector<size_t> branch_of;
    bool header = false;
    for (size_t start = 0; start <= source.size();) {
        const size_t end = std::min(source.find('\n', start), source.size());
        const std::string_view raw = source.substr(start, end - start);
        start = end + 1;
        const std::string item = trim(raw);
        if (item.empty() || item.starts_with("%%") || item.starts_with("::")) {
            continue;
        }
        if (!header) {
            header = true;  // "mindmap"
            continue;
        }
        size_t indent = 0;
        for (const char c : raw) {
            if (c == ' ') {
                ++indent;
            } else if (c == '\t') {
                indent += 4;
            } else {
                break;
            }
        }
        while (!parents.empty() && parents.back().first >= indent) {
            parents.pop_back();
        }
        if ((parents.empty() && !graph.nodes.empty()) || graph.nodes.size() >= kMaxNodes) {
            return std::nullopt;  // two roots, or too large
        }
        const int id = graph.node("m" + std::to_string(graph.nodes.size()));
        Node& node = graph.nodes[static_cast<size_t>(id)];
        read_shape(item, node);
        // One colour for each main branch.
        size_t branch = 0;
        if (parents.size() == 1) {
            branch = ++branches;
        } else if (!parents.empty()) {
            branch = branch_of[static_cast<size_t>(parents.back().second)];
        }
        branch_of.push_back(branch);
        if (branch > 0) {
            node.stroke = theme.chart_colors[(branch - 1) % theme.chart_colors.size()];
        }
        if (!parents.empty()) {
            Edge edge;
            edge.from = parents.back().second;
            edge.to = id;
            edge.head = Marker::None;
            graph.edges.push_back(std::move(edge));
        }
        parents.emplace_back(indent, id);
    }
    if (graph.nodes.empty()) {
        return std::nullopt;
    }
    return draw_graph(graph, theme);
}

}  // namespace vellum::render::diagram
