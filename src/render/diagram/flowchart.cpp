// SPDX-License-Identifier: MIT
// Parsing of flowcharts and state diagrams.
#include <regex>

#include "render/diagram/graph.h"

namespace vellum::render::diagram {

namespace {

bool is_id_char(char c) {
    const auto u = static_cast<unsigned char>(c);
    return u >= 0x80 || std::isalnum(u) != 0 || c == '_';
}

void skip_spaces(std::string_view& rest) {
    rest.remove_prefix(std::min(rest.find_first_not_of(" \t"), rest.size()));
}

// Reads `id` and, if present, its shape and text.
bool read_node(std::string_view& rest, Graph& graph, int& out) {
    skip_spaces(rest);
    size_t length = 0;
    while (length < rest.size() && is_id_char(rest[length])) {
        ++length;
    }
    if (length == 0) {
        return false;
    }
    out = graph.node(std::string(rest.substr(0, length)));
    rest.remove_prefix(length);

    struct Wrap {
        std::string_view open;
        std::string_view close;
        Shape shape;
    };
    static constexpr Wrap kWraps[] = {
        {"(((", ")))", Shape::End}, {"((", "))", Shape::Circle},   {"([", "])", Shape::Stadium},
        {"[[", "]]", Shape::Rect},  {"[(", ")]", Shape::Database}, {"{{", "}}", Shape::Hexagon},
        {"[/", "/]", Shape::Rect},  {"(", ")", Shape::Round},      {"[", "]", Shape::Rect},
        {"{", "}", Shape::Diamond}, {">", "]", Shape::Rect},
    };
    for (const Wrap& wrap : kWraps) {
        if (!rest.starts_with(wrap.open)) {
            continue;
        }
        std::string_view body = rest.substr(wrap.open.size());
        // A quoted text may contain the closing delimiter.
        const size_t quote = body.starts_with('"') ? body.find('"', 1) : 0;
        if (quote == std::string_view::npos) {
            return false;
        }
        const size_t end = body.find(wrap.close, quote);
        // "[(text) and more]" is not a cylinder: try the next shape.
        if (end == std::string_view::npos) {
            continue;
        }
        Node& node = graph.nodes[static_cast<size_t>(out)];
        node.text = clean_label(body.substr(0, end));
        node.shape = wrap.shape;
        rest = body.substr(end + wrap.close.size());
        break;
    }
    if (rest.starts_with(":::")) {
        rest.remove_prefix(3);
        size_t used = 0;
        while (used < rest.size() && (is_id_char(rest[used]) || rest[used] == '-')) {
            ++used;
        }
        graph.nodes[static_cast<size_t>(out)].classes.emplace_back(rest.substr(0, used));
        rest.remove_prefix(used);
    }
    return true;
}

// "classDef name ...", "class a,b name" and "style a ...".
bool read_style(Graph& graph, const std::string& word, const std::string& argument) {
    if (word != "style" && word != "classDef" && word != "class") {
        return false;
    }
    const size_t space = argument.find(' ');
    if (space == std::string::npos) {
        return true;
    }
    const std::string first = argument.substr(0, space);
    const std::string rest = trim(std::string_view(argument).substr(space + 1));
    for (size_t at = 0; at < first.size();) {
        size_t comma = first.find(',', at);
        comma = comma == std::string::npos ? first.size() : comma;
        const std::string name = first.substr(at, comma - at);
        at = comma + 1;
        if (word == "classDef") {
            graph.class_styles[name] = rest;
        } else if (const auto found = graph.ids.find(name); found != graph.ids.end()) {
            Node& node = graph.nodes[static_cast<size_t>(found->second)];
            if (word == "style") {
                node.style = rest;
            } else {
                node.classes.push_back(rest.substr(0, rest.find(';')));
            }
        }
    }
    return true;
}

bool read_group(std::string_view& rest, Graph& graph, std::vector<int>& out) {
    out.clear();
    do {
        int node = 0;
        if (!read_node(rest, graph, node)) {
            return false;
        }
        out.push_back(node);
        skip_spaces(rest);
        if (!rest.starts_with('&')) {
            return true;
        }
        rest.remove_prefix(1);
    } while (out.size() < kMaxNodes);
    return false;
}

bool read_link(std::string_view& rest, Edge& edge) {
    // "-- text -->" and variants; then the bare arrow with optional |text|.
    static const std::regex with_text(
        R"(^(--|==|-\.)(?![->=.])\s*([^|]+?)\s*(\.+->|\.+-|-{2,}>|={2,}>|-{3,}|={3,}))");
    static const std::regex plain(R"(^<?(-\.+->?|-{2,}[>xo]?|={2,}>?))");
    std::match_results<std::string_view::const_iterator> match;
    std::string opener;
    std::string closer;
    if (std::regex_search(rest.begin(), rest.end(), match, with_text)) {
        opener = match[1];
        closer = match[3];
        edge.text = clean_label(match[2].str());
    } else if (std::regex_search(rest.begin(), rest.end(), match, plain)) {
        opener = closer = match[1];
    } else {
        return false;
    }
    if (match[0].first != match[0].second && *match[0].first == '<') {
        edge.tail = Marker::Arrow;
    }
    edge.dashed = opener.find('.') != std::string::npos;
    edge.thick = opener.front() == '=';
    edge.head = closer.back() == '>' || closer.back() == 'x' || closer.back() == 'o' ? Marker::Arrow
                                                                                     : Marker::None;
    rest.remove_prefix(static_cast<size_t>(match.length(0)));
    skip_spaces(rest);
    if (rest.starts_with('|')) {
        const size_t end = rest.find('|', 1);
        if (end == std::string_view::npos) {
            return false;
        }
        edge.text = clean_label(rest.substr(1, end - 1));
        rest.remove_prefix(end + 1);
    }
    return true;
}

// Splits a line at the ';' that are not inside a text.
std::vector<std::string> statements(const std::string& line) {
    std::vector<std::string> out(1);
    int depth = 0;
    bool quoted = false;
    for (const char c : line) {
        quoted = c == '"' ? !quoted : quoted;
        depth += !quoted && (c == '[' || c == '(' || c == '{') ? 1 : 0;
        depth -= !quoted && (c == ']' || c == ')' || c == '}') ? 1 : 0;
        if (c == ';' && !quoted && depth <= 0) {
            out.emplace_back();
        } else {
            out.back() += c;
        }
    }
    return out;
}

// "subgraph id [Title]", "subgraph id[\"Title\"]" or "subgraph A title".
void open_subgraph(Graph& graph, const std::string& rest) {
    const size_t bracket = rest.find('[');
    if (bracket != std::string::npos && rest.back() == ']') {
        graph.open_cluster(
            trim(std::string_view(rest).substr(0, bracket)),
            clean_label(std::string_view(rest).substr(bracket + 1, rest.size() - bracket - 2)));
    } else {
        graph.open_cluster(clean_label(rest), clean_label(rest));
    }
}

}  // namespace

std::optional<Diagram> flowchart(const std::vector<std::string>& lines, const Theme& theme) {
    Graph graph;
    for (size_t i = 0; i < lines.size(); ++i) {
        for (const std::string& raw : statements(lines[i])) {
            const std::string statement = trim(raw);
            const std::string word = statement.substr(0, statement.find_first_of(" \t"));
            const std::string argument = trim(std::string_view(statement).substr(word.size()));
            if (i == 0 && (word == "graph" || word == "flowchart")) {
                if (!argument.empty()) {
                    graph.direction = argument;
                }
                continue;
            }
            if (statement.empty() || word == "linkStyle" || word == "click") {
                continue;
            }
            if (read_style(graph, word, argument)) {
                continue;
            }
            if (word == "subgraph") {
                if (argument.empty() || graph.clusters.size() >= kMaxClusters) {
                    return std::nullopt;
                }
                open_subgraph(graph, argument);
                continue;
            }
            if (statement == "end") {
                if (!graph.close_cluster()) {
                    return std::nullopt;
                }
                continue;
            }
            if (word == "direction") {
                if (graph.open >= 0) {
                    graph.clusters[static_cast<size_t>(graph.open)].direction = argument;
                }
                continue;
            }
            std::string_view rest = statement;
            std::vector<int> left;
            std::vector<int> right;
            if (!read_group(rest, graph, left)) {
                return std::nullopt;
            }
            while (!rest.empty()) {
                Edge edge;
                if (!read_link(rest, edge) || !read_group(rest, graph, right)) {
                    return std::nullopt;
                }
                for (const int from : left) {
                    for (const int to : right) {
                        edge.from = from;
                        edge.to = to;
                        graph.edges.push_back(edge);
                        if (graph.edges.size() > kMaxEdges) {
                            return std::nullopt;
                        }
                    }
                }
                left = right;
            }
            if (graph.nodes.size() > kMaxNodes) {
                return std::nullopt;
            }
        }
    }
    if (graph.open >= 0) {
        return std::nullopt;
    }
    apply_styles(graph);
    return draw_graph(graph, theme);
}

std::optional<Diagram> state(const std::vector<std::string>& lines, const Theme& theme) {
    static const std::regex transition(
        R"(^(\[\*\]|[^\s:\[\]{}]+)\s*-->\s*(\[\*\]|[^\s:\[\]{}]+)\s*(?::\s*(.*))?$)");
    static const std::regex alias(R"re(^state\s+"([^"]*)"\s+as\s+(\S+)$)re");
    static const std::regex described(R"(^([^\s:\[\]{}]+)\s*:\s*(.*)$)");
    Graph graph;
    static const std::regex composite(R"re(^state\s+(?:"([^"]*)"\s+as\s+)?([^\s"{}]+)\s*\{$)re");
    auto state_node = [&](const std::string& id, bool source) {
        // Each composite state has its own start and end.
        const std::string key =
            id == "[*]" ? (source ? "[*]>" : ">[*]") + std::to_string(graph.open) : id;
        const int node = graph.node(key);
        Node& data = graph.nodes[static_cast<size_t>(node)];
        if (id == "[*]") {
            data.text.clear();
            data.shape = source ? Shape::Start : Shape::End;
        } else if (data.shape == Shape::Rect) {
            data.shape = Shape::Round;
        }
        return node;
    };
    static const std::regex noted(R"(^note (?:right|left) of ([^\s:\[\]{}]+)\s*(?::\s*(.*))?$)");
    std::vector<int> notes;
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        std::smatch match;
        if (std::regex_match(line, match, noted)) {
            std::string text = match[2].matched ? clean_label(match[2].str()) : std::string();
            if (!match[2].matched) {
                for (++i; i < lines.size() && lines[i] != "end note"; ++i) {
                    text += (text.empty() ? "" : "\n") + lines[i];
                }
                if (i >= lines.size()) {
                    return std::nullopt;
                }
            }
            Edge edge;
            edge.from = state_node(match[1], true);
            edge.to = graph.node("note>" + std::to_string(notes.size()));
            edge.dashed = true;
            edge.head = Marker::None;
            graph.nodes[static_cast<size_t>(edge.to)].text = std::move(text);
            notes.push_back(edge.to);
            graph.edges.push_back(std::move(edge));
        } else if (line.starts_with("direction ")) {
            graph.direction = trim(std::string_view(line).substr(10));
        } else if (std::regex_match(line, match, composite)) {
            if (graph.clusters.size() >= kMaxClusters) {
                return std::nullopt;
            }
            graph.open_cluster(match[2],
                               match[1].matched ? clean_label(match[1].str()) : match[2].str());
        } else if (line == "}") {
            if (!graph.close_cluster()) {
                return std::nullopt;
            }
        } else if (std::regex_match(line, match, transition)) {
            const int from = state_node(match[1], true);
            const int to = state_node(match[2], false);
            Edge edge;
            edge.from = from;
            edge.to = to;
            edge.text = clean_label(match[3].str());
            graph.edges.push_back(std::move(edge));
        } else if (std::regex_match(line, match, alias)) {
            const int node = state_node(match[2], true);
            graph.nodes[static_cast<size_t>(node)].text = clean_label(match[1].str());
        } else if (std::regex_match(line, match, described)) {
            const int node = state_node(match[1], true);
            graph.nodes[static_cast<size_t>(node)].text = clean_label(match[2].str());
        } else {
            return std::nullopt;
        }
        if (graph.nodes.size() > kMaxNodes || graph.edges.size() > kMaxEdges) {
            return std::nullopt;
        }
    }
    if (graph.open >= 0) {
        return std::nullopt;
    }
    apply_styles(graph);
    for (const int note : notes) {
        graph.nodes[static_cast<size_t>(note)].stroke = theme.chart_colors[2];
    }
    return draw_graph(graph, theme);
}

}  // namespace vellum::render::diagram
