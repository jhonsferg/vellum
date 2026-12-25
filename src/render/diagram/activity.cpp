// SPDX-License-Identifier: MIT
// Parsing of PlantUML activity diagrams (":action;" syntax).
#include <regex>

#include "render/diagram/graph.h"

namespace vellum::render::diagram {

namespace {

// End still to be linked with what follows.
struct Exit {
    int node;
    std::string label;
};

struct Block {
    enum class Kind { If, While, Repeat, Fork, Partition };
    Kind kind;
    int node = -1;  // diamond or bar; in "repeat", the first step
    std::vector<Exit> exits;
    bool has_else = false;
};

class Activity {
   public:
    Graph graph;

    // false on any line that is not understood.
    bool read(const std::string& line);
    [[nodiscard]] bool finished() const { return blocks_.empty() && action_.empty(); }

   private:
    int add(Shape shape, const std::string& text) {
        const int index = graph.node("#" + std::to_string(graph.nodes.size()));
        Node& node = graph.nodes[static_cast<size_t>(index)];
        node.shape = shape;
        node.text = text;
        return index;
    }
    // Creates the step; every pending end arrives at it.
    int step(Shape shape, const std::string& text) {
        const int node = add(shape, text);
        for (const Exit& exit : pending_) {
            connect(exit.node, node, exit.label.empty() ? arrow_ : exit.label);
        }
        arrow_.clear();
        pending_ = {{node, ""}};
        for (Block& block : blocks_) {
            if (block.kind == Block::Kind::Repeat && block.node < 0) {
                block.node = node;
            }
        }
        return node;
    }
    void connect(int from, int to, const std::string& label) {
        Edge edge;
        edge.from = from;
        edge.to = to;
        edge.text = label;
        graph.edges.push_back(std::move(edge));
    }
    [[nodiscard]] bool inside(Block::Kind kind) const {
        return !blocks_.empty() && blocks_.back().kind == kind;
    }
    void keep_exits() {
        Block& block = blocks_.back();
        block.exits.insert(block.exits.end(), pending_.begin(), pending_.end());
    }

    std::vector<Exit> pending_;
    std::vector<Block> blocks_;
    std::string arrow_;   // text of "-> text;"
    std::string action_;  // action spanning several lines
};

bool Activity::read(const std::string& line) {
    static const std::regex branch(R"(^if ?\((.*)\) ?then(?: ?\((.*)\))?$)");
    static const std::regex other_branch(R"(^else ?if ?\((.*)\) ?then(?: ?\((.*)\))?$)");
    static const std::regex otherwise(R"(^else(?: ?\((.*)\))?$)");
    static const std::regex loop(R"(^while ?\((.*?)\)(?: ?is ?\((.*)\))?$)");
    static const std::regex loop_end(R"(^end ?while(?: ?\((.*)\))?$)");
    static const std::regex again(
        R"(^repeat ?while ?\((.*?)\)(?: ?is ?\((.*?)\))?(?: ?not ?\((.*)\))?;?$)");
    static const std::regex partition(R"re(^partition (?:"([^"]+)"|([^{ "]+))(?: #\w+)? ?\{$)re");
    std::smatch m;

    if (!action_.empty() || line.starts_with(':')) {
        action_ += action_.empty() ? line.substr(1) : "\n" + line;
        if (action_.ends_with(';')) {
            action_.pop_back();
            step(Shape::Round, clean_label(action_));
            action_.clear();
        }
        return true;
    }
    if (line == "start") {
        step(Shape::Start, "");
    } else if (line == "stop" || line == "end") {
        step(Shape::End, "");
        pending_.clear();
    } else if (line == "detach" || line == "kill") {
        pending_.clear();
    } else if (line.starts_with("->") && line.ends_with(';')) {
        arrow_ = clean_label(line.substr(2, line.size() - 3));
    } else if (std::regex_match(line, m, branch)) {
        const int node = step(Shape::Diamond, clean_label(m[1].str()));
        blocks_.push_back({Block::Kind::If, node, {}, false});
        pending_ = {{node, clean_label(m[2].str())}};
    } else if (std::regex_match(line, m, other_branch)) {
        if (!inside(Block::Kind::If) || blocks_.back().has_else) {
            return false;
        }
        keep_exits();
        pending_ = {{blocks_.back().node, "no"}};
        blocks_.back().node = step(Shape::Diamond, clean_label(m[1].str()));
        pending_ = {{blocks_.back().node, clean_label(m[2].str())}};
    } else if (std::regex_match(line, m, otherwise)) {
        if (!inside(Block::Kind::If) || blocks_.back().has_else) {
            return false;
        }
        keep_exits();
        blocks_.back().has_else = true;
        pending_ = {{blocks_.back().node, clean_label(m[1].str())}};
    } else if (line == "endif") {
        if (!inside(Block::Kind::If)) {
            return false;
        }
        keep_exits();
        if (!blocks_.back().has_else) {
            blocks_.back().exits.push_back({blocks_.back().node, ""});
        }
        pending_ = std::move(blocks_.back().exits);
        blocks_.pop_back();
    } else if (std::regex_match(line, m, again)) {
        if (!inside(Block::Kind::Repeat) || blocks_.back().node < 0) {
            return false;
        }
        const int first = blocks_.back().node;
        blocks_.pop_back();
        const int node = step(Shape::Diamond, clean_label(m[1].str()));
        connect(node, first, clean_label(m[2].str()));
        pending_ = {{node, clean_label(m[3].str())}};
    } else if (line == "repeat") {
        blocks_.push_back({Block::Kind::Repeat, -1, {}, false});
    } else if (std::regex_match(line, m, loop)) {
        const int node = step(Shape::Diamond, clean_label(m[1].str()));
        blocks_.push_back({Block::Kind::While, node, {}, false});
        pending_ = {{node, clean_label(m[2].str())}};
    } else if (std::regex_match(line, m, loop_end)) {
        if (!inside(Block::Kind::While)) {
            return false;
        }
        const int node = blocks_.back().node;
        for (const Exit& exit : pending_) {
            connect(exit.node, node, exit.label);
        }
        blocks_.pop_back();
        pending_ = {{node, clean_label(m[1].str())}};
    } else if (line == "fork") {
        const int bar = step(Shape::Bar, "");
        blocks_.push_back({Block::Kind::Fork, bar, {}, false});
    } else if (line == "fork again") {
        if (!inside(Block::Kind::Fork)) {
            return false;
        }
        keep_exits();
        pending_ = {{blocks_.back().node, ""}};
    } else if (line == "end fork" || line == "endfork") {
        if (!inside(Block::Kind::Fork)) {
            return false;
        }
        keep_exits();
        pending_ = std::move(blocks_.back().exits);
        blocks_.pop_back();
        step(Shape::Bar, "");
    } else if (std::regex_match(line, m, partition)) {
        if (graph.clusters.size() >= kMaxClusters) {
            return false;
        }
        const std::string title = m[1].matched ? m[1].str() : m[2].str();
        graph.open_cluster("#p" + std::to_string(graph.clusters.size()), title);
        blocks_.push_back({Block::Kind::Partition, -1, {}, false});
    } else if (line == "}") {
        if (!inside(Block::Kind::Partition)) {
            return false;
        }
        graph.close_cluster();
        blocks_.pop_back();
    } else {
        return false;
    }
    return true;
}

}  // namespace

std::optional<Diagram> activity(const std::vector<std::string>& lines, const Theme& theme) {
    Activity activity;
    for (const std::string& line : lines) {
        const std::string word = line.substr(0, line.find(' '));
        if (word == "@startuml" || word == "@enduml" || word == "skinparam") {
            continue;
        }
        if (word == "title") {
            activity.graph.title = clean_label(std::string_view(line).substr(word.size()));
            continue;
        }
        if (!activity.read(line) || activity.graph.nodes.size() > kMaxNodes ||
            activity.graph.edges.size() > kMaxEdges) {
            return std::nullopt;
        }
    }
    return activity.finished() ? draw_graph(activity.graph, theme) : std::nullopt;
}

}  // namespace vellum::render::diagram
