// SPDX-License-Identifier: MIT
// Layered layout and drawing of graphs.
#include <algorithm>
#include <cmath>

#include "include/core/SkPathBuilder.h"
#include "include/core/SkPictureRecorder.h"
#include "render/diagram/geometry.h"
#include "render/diagram/graph.h"

namespace vellum::render::diagram {

namespace {

constexpr float kClusterPad = 16.0F;

// A vertex of the layout: a real item or a waypoint of an edge that crosses
// several layers.
struct Vertex {
    int rank = 0;
    float across = 0.0F;  // size across the flow
    float along = 0.0F;   // size along the flow
    float x = 0.0F;       // centre across the flow
    float y = 0.0F;       // centre along the flow
    std::vector<int> up;
    std::vector<int> down;
};

// Edge between items of the same level.
struct Link {
    int from = 0;
    int to = 0;
    SkSize label{0.0F, 0.0F};
    size_t edge = 0;    // index in the graph
    bool ends = false;  // carries text next to the ends
};

// Result of arranging one level, with the origin at the top left.
struct Level {
    std::vector<SkRect> boxes;                 // one per item
    std::vector<std::vector<SkPoint>> routes;  // one per edge, centre to centre
    SkSize size{0.0F, 0.0F};
};

// Assigns layers (ignoring the edges that close cycles).
std::vector<int> assign_ranks(size_t count, const std::vector<Link>& links) {
    std::vector<std::vector<int>> out(count);
    for (size_t e = 0; e < links.size(); ++e) {
        out[static_cast<size_t>(links[e].from)].push_back(static_cast<int>(e));
    }
    std::vector<int> state(count, 0);
    std::vector<bool> back(links.size(), false);
    std::vector<int> order;
    auto visit = [&](auto&& self, int node) -> void {
        state[static_cast<size_t>(node)] = 1;
        for (const int e : out[static_cast<size_t>(node)]) {
            const int to = links[static_cast<size_t>(e)].to;
            if (state[static_cast<size_t>(to)] == 1) {
                back[static_cast<size_t>(e)] = true;
            } else if (state[static_cast<size_t>(to)] == 0) {
                self(self, to);
            }
        }
        state[static_cast<size_t>(node)] = 2;
        order.push_back(node);
    };
    for (size_t i = 0; i < count; ++i) {
        if (state[i] == 0) {
            visit(visit, static_cast<int>(i));
        }
    }
    std::vector<int> rank(count, 0);
    for (auto it = order.rbegin(); it != order.rend(); ++it) {
        for (const int e : out[static_cast<size_t>(*it)]) {
            const Link& edge = links[static_cast<size_t>(e)];
            if (!back[static_cast<size_t>(e)] && edge.to != edge.from) {
                auto& target = rank[static_cast<size_t>(edge.to)];
                target = std::max(target, rank[static_cast<size_t>(*it)] + 1);
            }
        }
    }
    return rank;
}

// Brings each vertex closer to the mean of its neighbours without overlaps.
void align(std::vector<Vertex>& vertices, const std::vector<std::vector<int>>& layers) {
    constexpr float kGap = 30.0F;
    for (int pass = 0; pass < 12; ++pass) {
        const bool downwards = pass % 2 == 0;
        for (size_t step = 0; step < layers.size(); ++step) {
            const auto& layer = layers[downwards ? step : layers.size() - 1 - step];
            std::vector<float> wanted;
            for (const int v : layer) {
                const Vertex& vertex = vertices[static_cast<size_t>(v)];
                const auto& near = downwards ? vertex.up : vertex.down;
                float sum = 0.0F;
                for (const int n : near) {
                    sum += vertices[static_cast<size_t>(n)].x;
                }
                wanted.push_back(near.empty() ? vertex.x : sum / static_cast<float>(near.size()));
            }
            // Mean of pushing to the right and to the left.
            std::vector<float> left = wanted;
            std::vector<float> right = wanted;
            auto distance = [&](size_t a, size_t b) {
                return ((vertices[static_cast<size_t>(layer[a])].across +
                         vertices[static_cast<size_t>(layer[b])].across) *
                        0.5F) +
                       kGap;
            };
            for (size_t i = 1; i < layer.size(); ++i) {
                left[i] = std::max(left[i], left[i - 1] + distance(i - 1, i));
            }
            for (size_t i = layer.size(); i-- > 1;) {
                right[i - 1] = std::min(right[i - 1], right[i] - distance(i - 1, i));
            }
            for (size_t i = 0; i < layer.size(); ++i) {
                vertices[static_cast<size_t>(layer[i])].x = (left[i] + right[i]) * 0.5F;
            }
            for (size_t i = 1; i < layer.size(); ++i) {
                float& x = vertices[static_cast<size_t>(layer[i])].x;
                x = std::max(x, vertices[static_cast<size_t>(layer[i - 1])].x + distance(i - 1, i));
            }
        }
    }
}

std::optional<Level> arrange(const std::vector<SkSize>& items, const std::vector<Link>& links,
                             const std::string& direction) {
    const bool horizontal = direction == "LR" || direction == "RL";
    std::vector<Vertex> vertices;
    const std::vector<int> rank = assign_ranks(items.size(), links);
    for (size_t i = 0; i < items.size(); ++i) {
        Vertex vertex;
        vertex.rank = rank[i];
        vertex.across = horizontal ? items[i].height() : items[i].width();
        vertex.along = horizontal ? items[i].width() : items[i].height();
        vertices.push_back(vertex);
    }

    // Waypoints for long edges.
    std::vector<std::vector<int>> chains;
    for (const Link& edge : links) {
        const int a = rank[static_cast<size_t>(edge.from)];
        const int b = rank[static_cast<size_t>(edge.to)];
        std::vector<int> chain{edge.from};
        const int step = b >= a ? 1 : -1;
        for (int r = a + step; a != b && r != b; r += step) {
            Vertex vertex;
            vertex.rank = r;
            vertex.across = 12.0F;
            chain.push_back(static_cast<int>(vertices.size()));
            vertices.push_back(vertex);
            if (vertices.size() > 1500) {
                return std::nullopt;
            }
        }
        chain.push_back(edge.to);
        for (size_t i = 0; a != b && i + 1 < chain.size(); ++i) {
            const int high = step > 0 ? chain[i] : chain[i + 1];
            const int low = step > 0 ? chain[i + 1] : chain[i];
            vertices[static_cast<size_t>(high)].down.push_back(low);
            vertices[static_cast<size_t>(low)].up.push_back(high);
        }
        chains.push_back(std::move(chain));
    }

    int last = 0;
    for (const Vertex& vertex : vertices) {
        last = std::max(last, vertex.rank);
    }
    std::vector<std::vector<int>> layers(static_cast<size_t>(last) + 1);
    for (size_t i = 0; i < vertices.size(); ++i) {
        layers[static_cast<size_t>(vertices[i].rank)].push_back(static_cast<int>(i));
    }
    // Barycentre ordering, to cross less.
    std::vector<float> position(vertices.size(), 0.0F);
    auto renumber = [&](const std::vector<int>& layer) {
        for (size_t i = 0; i < layer.size(); ++i) {
            position[static_cast<size_t>(layer[i])] = static_cast<float>(i);
        }
    };
    std::ranges::for_each(layers, renumber);
    for (int pass = 0; pass < 8; ++pass) {
        const bool downwards = pass % 2 == 0;
        for (size_t step = 1; step < layers.size(); ++step) {
            auto& layer = layers[downwards ? step : layers.size() - 1 - step];
            auto barycenter = [&](int v) {
                const Vertex& vertex = vertices[static_cast<size_t>(v)];
                const auto& near = downwards ? vertex.up : vertex.down;
                float sum = 0.0F;
                for (const int n : near) {
                    sum += position[static_cast<size_t>(n)];
                }
                return near.empty() ? position[static_cast<size_t>(v)]
                                    : sum / static_cast<float>(near.size());
            };
            std::vector<std::pair<float, int>> keyed;
            for (const int v : layer) {
                keyed.emplace_back(barycenter(v), v);
            }
            std::ranges::stable_sort(keyed, {}, &std::pair<float, int>::first);
            for (size_t i = 0; i < layer.size(); ++i) {
                layer[i] = keyed[i].second;
            }
            renumber(layer);
        }
    }

    // Spacing between layers: leaves room for the edge texts.
    float rank_gap = 44.0F;
    for (const Link& edge : links) {
        if (edge.ends) {
            const float text = horizontal ? edge.label.width() : edge.label.height();
            rank_gap = std::max(rank_gap, text + 80.0F);
        }
        if (edge.label.width() > 0.0F) {
            rank_gap =
                std::max(rank_gap, (horizontal ? edge.label.width() : edge.label.height()) + 34.0F);
        }
    }
    float along = 0.0F;
    for (const auto& layer : layers) {
        float thickness = 0.0F;
        float x = 0.0F;
        for (const int v : layer) {
            Vertex& vertex = vertices[static_cast<size_t>(v)];
            thickness = std::max(thickness, vertex.along);
            vertex.x = x + (vertex.across * 0.5F);
            x += vertex.across + 30.0F;
        }
        for (const int v : layer) {
            vertices[static_cast<size_t>(v)].x -= x * 0.5F;
            vertices[static_cast<size_t>(v)].y = along + (thickness * 0.5F);
        }
        along += thickness + rank_gap;
    }
    along -= rank_gap;
    align(vertices, layers);

    const bool flipped = direction == "BT" || direction == "RL";
    auto place = [&](const Vertex& v) {
        const float y = flipped ? along - v.y : v.y;
        return horizontal ? SkPoint{y, v.x} : SkPoint{v.x, y};
    };

    Level level;
    for (size_t i = 0; i < items.size(); ++i) {
        const SkPoint c = place(vertices[i]);
        level.boxes.push_back(SkRect::MakeXYWH(c.x() - (items[i].width() * 0.5F),
                                               c.y() - (items[i].height() * 0.5F), items[i].width(),
                                               items[i].height()));
    }

    std::map<std::pair<int, int>, int> seen;
    // How many edges join each pair and the size of the largest text.
    std::map<std::pair<int, int>, std::pair<int, float>> shared;
    for (const Link& link : links) {
        auto& [total, spread] = shared[std::minmax(link.from, link.to)];
        ++total;
        spread = std::max(spread, horizontal ? link.label.height() : link.label.width());
    }
    for (size_t e = 0; e < links.size(); ++e) {
        const Link& edge = links[e];
        std::vector<SkPoint> route;
        for (const int v : chains[e]) {
            route.push_back(place(vertices[static_cast<size_t>(v)]));
        }
        const Vertex& from = vertices[static_cast<size_t>(edge.from)];
        const Vertex& to = vertices[static_cast<size_t>(edge.to)];
        // Back-and-forth, repeated or same-layer edges are curved to one side so as not
        // to cover each other.
        const int repeat = seen[std::minmax(edge.from, edge.to)]++;
        if (edge.from == edge.to) {
            const SkRect box = level.boxes[static_cast<size_t>(edge.from)];
            route = {{box.right() - 10.0F, box.top()},
                     {box.right() + 26.0F, box.top() - 14.0F},
                     {box.right() + 26.0F, box.centerY()},
                     {box.right(), box.centerY()}};
        } else if (const auto [total, spread] = shared[std::minmax(edge.from, edge.to)];
                   (total > 1 || from.rank == to.rank) && route.size() == 2) {
            const SkPoint middle{(route[0].x() + route[1].x()) * 0.5F,
                                 (route[0].y() + route[1].y()) * 0.5F};
            // The curve passes at half the offset of the control point.
            const float apart = 2.0F * std::max(spread + 14.0F, 34.0F);
            const float bend =
                total > 1
                    ? (static_cast<float>(repeat) - (static_cast<float>(total - 1) * 0.5F)) * apart
                    : 34.0F;
            route.insert(route.begin() + 1,
                         middle + (horizontal ? SkVector{0.0F, bend} : SkVector{bend, 0.0F}));
        }
        level.routes.push_back(std::move(route));
    }

    // Everything is shifted to start at (0, 0).
    SkRect bounds = level.boxes.empty() ? SkRect::MakeEmpty() : level.boxes.front();
    for (const SkRect& box : level.boxes) {
        bounds.join(box);
    }
    for (size_t e = 0; e < links.size(); ++e) {
        for (const SkPoint p : level.routes[e]) {
            const float w = std::max(links[e].label.width(), 4.0F);
            bounds.join(SkRect::MakeXYWH(p.x() - (w * 0.5F), p.y() - 2.0F, w, 4.0F));
        }
    }
    for (SkRect& box : level.boxes) {
        box.offset(-bounds.left(), -bounds.top());
    }
    for (auto& route : level.routes) {
        for (SkPoint& p : route) {
            p -= {bounds.left(), bounds.top()};
        }
    }
    level.size = {bounds.width(), bounds.height()};
    return level;
}

// Laid-out content of a node.
struct Art {
    Label title;
    Label stereotype;
    Label attributes;
    Label methods;
};

SkSize node_size(const Node& node, const Art& art) {
    const Label& label = art.title;
    if (node.shape == Shape::Class) {
        const float w = std::max({label.width, art.stereotype.width, art.attributes.width,
                                  art.methods.width, 60.0F}) +
                        24.0F;
        float h = label.height + art.stereotype.height + 16.0F;
        for (const Label* part : {&art.attributes, &art.methods}) {
            h += part->empty() ? 8.0F : part->height + 12.0F;
        }
        return {w, h};
    }
    if (node.shape == Shape::Bar) {
        return {90.0F, 6.0F};
    }
    if (node.shape == Shape::Start) {
        return {18.0F, 18.0F};
    }
    if (node.shape == Shape::End && label.empty()) {
        return {22.0F, 22.0F};
    }
    float w = std::max(label.width + 32.0F, 52.0F);
    float h = std::max(label.height + 18.0F, 36.0F);
    if (node.shape == Shape::Diamond) {
        w = (label.width * 1.45F) + 36.0F;
        h = (label.height * 1.6F) + 30.0F;
    } else if (node.shape == Shape::Circle || node.shape == Shape::End) {
        w = h = std::max(label.width, label.height) + 26.0F;
    } else if (node.shape == Shape::Database) {
        h += 14.0F;
    }
    return {w, h};
}

void draw_class(SkCanvas* canvas, const Art& art, const SkRect& box, const Theme& theme) {
    canvas->drawRoundRect(box, 5.0F, 5.0F, fill_paint(theme.diagram_node_color));
    float y = box.top() + 8.0F;
    for (const Label* part : {&art.stereotype, &art.title}) {
        part->draw_centered(canvas, box.centerX(), y + (part->height * 0.5F));
        y += part->height;
    }
    y += 8.0F;
    for (const Label* part : {&art.attributes, &art.methods}) {
        canvas->drawLine(box.left(), y, box.right(), y,
                         stroke_paint(theme.diagram_border_color, 1.0F));
        if (!part->empty()) {
            part->paragraph->paint(canvas, box.left() + 12.0F, y + 6.0F);
        }
        y += part->empty() ? 8.0F : part->height + 12.0F;
    }
    canvas->drawRoundRect(box, 5.0F, 5.0F, stroke_paint(theme.diagram_border_color));
}

void draw_node(SkCanvas* canvas, const Node& node, const Art& art, const SkRect& box,
               const Theme& theme) {
    const Label& label = art.title;
    if (node.shape == Shape::Class) {
        draw_class(canvas, art, box, theme);
        return;
    }
    const SkPaint body = fill_paint(node.fill.value_or(theme.diagram_node_color));
    const SkPaint border = stroke_paint(node.stroke.value_or(theme.diagram_border_color));
    const float cx = box.centerX();
    const float cy = box.centerY();
    auto both = [&](const SkPath& path) {
        canvas->drawPath(path, body);
        canvas->drawPath(path, border);
    };
    switch (node.shape) {
        case Shape::Bar:
            canvas->drawRoundRect(box, 3.0F, 3.0F, fill_paint(theme.diagram_line_color));
            return;
        case Shape::Start:
            canvas->drawCircle(cx, cy, 8.0F, fill_paint(theme.diagram_line_color));
            return;
        case Shape::End:
        case Shape::Circle:
            canvas->drawCircle(cx, cy, box.width() * 0.5F, body);
            canvas->drawCircle(cx, cy, box.width() * 0.5F, border);
            if (node.shape == Shape::End) {
                if (label.empty()) {
                    canvas->drawCircle(cx, cy, 6.0F, fill_paint(theme.diagram_line_color));
                } else {
                    canvas->drawCircle(cx, cy, (box.width() * 0.5F) - 4.0F, border);
                }
            }
            break;
        case Shape::Diamond: {
            SkPathBuilder path;
            path.moveTo(cx, box.top());
            path.lineTo(box.right(), cy);
            path.lineTo(cx, box.bottom());
            path.lineTo(box.left(), cy);
            path.close();
            both(path.detach());
            break;
        }
        case Shape::Hexagon: {
            SkPathBuilder path;
            path.moveTo(box.left() + 12.0F, box.top());
            path.lineTo(box.right() - 12.0F, box.top());
            path.lineTo(box.right(), cy);
            path.lineTo(box.right() - 12.0F, box.bottom());
            path.lineTo(box.left() + 12.0F, box.bottom());
            path.lineTo(box.left(), cy);
            path.close();
            both(path.detach());
            break;
        }
        case Shape::Database: {
            canvas->drawRoundRect(box, box.width() * 0.5F, 9.0F, body);
            canvas->drawRoundRect(box, box.width() * 0.5F, 9.0F, border);
            break;
        }
        default: {
            const float radius = node.shape == Shape::Stadium ? box.height() * 0.5F
                                 : node.shape == Shape::Round ? 12.0F
                                                              : 5.0F;
            canvas->drawRoundRect(box, radius, radius, body);
            canvas->drawRoundRect(box, radius, radius, border);
            break;
        }
    }
    label.draw_centered(canvas, cx, cy);
}

// Point on the node border towards `towards`.
SkPoint border_point(const Node& node, const SkRect& box, SkPoint towards) {
    const SkPoint center{box.centerX(), box.centerY()};
    SkVector d = towards - center;
    if (d.isZero()) {
        return center;
    }
    const float hw = box.width() * 0.5F;
    const float hh = box.height() * 0.5F;
    float t = 0.0F;
    if (node.shape == Shape::Circle || node.shape == Shape::Start || node.shape == Shape::End) {
        t = hw / d.length();
    } else if (node.shape == Shape::Diamond) {
        t = 1.0F / ((std::abs(d.x()) / hw) + (std::abs(d.y()) / hh));
    } else {
        t = 1.0F / std::max(std::abs(d.x()) / hw, std::abs(d.y()) / hh);
    }
    return center + SkVector{d.x() * t, d.y() * t};
}

void draw_marker(SkCanvas* canvas, Marker marker, SkPoint from, SkPoint tip, const Theme& theme) {
    const SkColor line = theme.diagram_line_color;
    if (marker == Marker::None) {
        return;
    }
    if (marker == Marker::Arrow) {
        arrow_head(canvas, from, tip, line);
        return;
    }
    SkVector d = tip - from;
    if (!d.normalize()) {
        return;
    }
    const float length = marker == Marker::Triangle ? 13.0F : 9.0F;
    const float half = marker == Marker::Triangle ? 7.0F : 5.0F;
    const SkVector side{-d.y() * half, d.x() * half};
    const SkVector step{d.x() * length, d.y() * length};
    SkPathBuilder path;
    path.moveTo(tip);
    path.lineTo(tip - step + side);
    if (marker != Marker::Triangle) {
        path.lineTo(tip - step - step);
    }
    path.lineTo(tip - step - side);
    path.close();
    const SkPath shape = path.detach();
    canvas->drawPath(shape,
                     fill_paint(marker == Marker::FilledDiamond ? line : theme.code_block_color));
    canvas->drawPath(shape, stroke_paint(line));
}

// Point that gives the direction in which the edge reaches an end.
SkPoint towards(const std::vector<SkPoint>& route, bool end) {
    const SkPoint tip = end ? route.back() : route.front();
    for (size_t i = 1; i < route.size(); ++i) {
        const SkPoint p = route[end ? route.size() - 1 - i : i];
        if (SkPoint::Distance(p, tip) > 0.5F) {
            return p;
        }
    }
    return tip;
}

// Places the clusters (inside out) and draws the whole.
class Composer {
   public:
    Composer(const Graph& graph, const Theme& theme) : graph_(graph), theme_(theme) {}

    std::optional<Diagram> run();

   private:
    // An item of a level: node (>= 0) or cluster (encoded as negative).
    static int cluster_item(int cluster) { return -2 - cluster; }
    [[nodiscard]] int parent_of(int item) const {
        return item >= 0 ? graph_.nodes[static_cast<size_t>(item)].cluster
                         : graph_.clusters[static_cast<size_t>(-2 - item)].parent;
    }
    // The ancestor of `item` (or itself) that is a direct child of `cluster`.
    [[nodiscard]] std::optional<int> child_of(int item, int cluster) const {
        while (parent_of(item) != cluster) {
            const int up = parent_of(item);
            if (up < 0) {
                return std::nullopt;
            }
            item = cluster_item(up);
        }
        return item;
    }
    bool layout(int cluster, const std::string& direction);
    [[nodiscard]] Measures measures() const;
    bool join_borders();
    void place(int cluster, SkPoint origin);
    [[nodiscard]] SkRect box_of(int item) const {
        return item >= 0 ? node_boxes_[static_cast<size_t>(item)]
                         : cluster_boxes_[static_cast<size_t>(-2 - item)];
    }

    const Graph& graph_;
    const Theme& theme_;
    std::vector<Art> art_;
    std::vector<Label> edge_labels_;
    std::vector<Label> titles_;
    std::vector<std::pair<int, int>> ends_;  // resolved ends of each edge
    std::map<int, std::pair<std::vector<int>, std::vector<Link>>> items_;
    std::map<int, Level> levels_;
    std::vector<SkRect> node_boxes_;
    std::vector<SkRect> cluster_boxes_;
    std::vector<std::vector<SkPoint>> routes_;
    std::vector<std::optional<SkPoint>> labels_at_;
    bool cubic_ = false;
    std::vector<bool> alias_;  // nodes that actually name a cluster
};

Measures Composer::measures() const {
    Measures out;
    for (size_t n = 0; n < graph_.nodes.size(); ++n) {
        out.nodes.push_back(node_size(graph_.nodes[n], art_[n]));
    }
    for (const Label& title : titles_) {
        out.titles.push_back({title.width, title.height});
    }
    for (const Label& label : edge_labels_) {
        out.edge_labels.push_back({label.width, label.height});
    }
    return out;
}

// Each edge goes from the border of its real source to that of its real target.
bool Composer::join_borders() {
    for (size_t e = 0; e < graph_.edges.size(); ++e) {
        std::vector<SkPoint>& route = routes_[e];
        const auto [a, b] = ends_[e];
        if (route.size() < 2) {
            return false;  // edge between a cluster and its own content
        }
        if (a != b) {
            const SkRect from = box_of(a);
            const SkRect to = box_of(b);
            route.front() = {from.centerX(), from.centerY()};
            route.back() = {to.centerX(), to.centerY()};
            const Node plain;
            route.front() =
                border_point(a >= 0 ? graph_.nodes[static_cast<size_t>(a)] : plain, from, route[1]);
            route.back() = border_point(b >= 0 ? graph_.nodes[static_cast<size_t>(b)] : plain, to,
                                        route[route.size() - 2]);
        }
    }
    return true;
}

bool Composer::layout(int cluster, const std::string& direction) {
    std::vector<int> items;
    std::vector<SkSize> sizes;
    for (size_t c = 0; c < graph_.clusters.size(); ++c) {
        if (graph_.clusters[c].parent != cluster) {
            continue;
        }
        const Cluster& child = graph_.clusters[c];
        const int index = static_cast<int>(c);
        if (!layout(index, child.direction.empty() ? direction : child.direction)) {
            return false;
        }
        const SkSize inner = levels_[index].size;
        items.push_back(cluster_item(index));
        sizes.push_back({std::max(inner.width(), titles_[c].width) + (2.0F * kClusterPad),
                         inner.height() + titles_[c].height + (2.0F * kClusterPad)});
    }
    for (size_t n = 0; n < graph_.nodes.size(); ++n) {
        if (graph_.nodes[n].cluster == cluster && !alias_[n]) {
            items.push_back(static_cast<int>(n));
            sizes.push_back(node_size(graph_.nodes[n], art_[n]));
        }
    }
    // Edges whose ends fall in two different items of this level.
    std::vector<Link> links;
    for (size_t e = 0; e < graph_.edges.size(); ++e) {
        const auto a = child_of(ends_[e].first, cluster);
        const auto b = child_of(ends_[e].second, cluster);
        if (!a || !b || (*a == *b && (*a < 0 || ends_[e].first != ends_[e].second))) {
            continue;
        }
        const auto index = [&](int item) {
            return static_cast<int>(std::ranges::find(items, item) - items.begin());
        };
        const bool cardinal =
            !graph_.edges[e].from_text.empty() || !graph_.edges[e].to_text.empty();
        links.push_back(
            {index(*a), index(*b), {edge_labels_[e].width, edge_labels_[e].height}, e, cardinal});
    }
    std::optional<Level> level = arrange(sizes, links, direction);
    if (!level) {
        return false;
    }
    levels_[cluster] = std::move(*level);
    items_[cluster] = {std::move(items), std::move(links)};
    return true;
}

void Composer::place(int cluster, SkPoint origin) {
    const Level& level = levels_[cluster];
    const auto& [items, links] = items_[cluster];
    for (size_t i = 0; i < items.size(); ++i) {
        const SkRect box = level.boxes[i].makeOffset(origin.x(), origin.y());
        if (items[i] >= 0) {
            node_boxes_[static_cast<size_t>(items[i])] = box;
            continue;
        }
        const int child = -2 - items[i];
        cluster_boxes_[static_cast<size_t>(child)] = box;
        const float spare = box.width() - levels_[child].size.width();
        place(child, {box.left() + (spare * 0.5F),
                      box.top() + titles_[static_cast<size_t>(child)].height + kClusterPad});
    }
    for (size_t l = 0; l < links.size(); ++l) {
        std::vector<SkPoint>& route = routes_[links[l].edge];
        for (const SkPoint p : level.routes[l]) {
            route.push_back(p + SkVector{origin.x(), origin.y()});
        }
    }
}

std::optional<Diagram> Composer::run() {
    for (const Node& node : graph_.nodes) {
        Art art;
        const bool dot =
            node.shape == Shape::Start || (node.shape == Shape::End && node.text.empty());
        const bool is_class = node.shape == Shape::Class;
        // With its own fill, the text must read on it whatever the theme.
        SkColor color = theme_.heading_color;
        if (node.color) {
            color = *node.color;
        } else if (node.fill) {
            const int light = (299 * static_cast<int>(SkColorGetR(*node.fill))) +
                              (587 * static_cast<int>(SkColorGetG(*node.fill))) +
                              (114 * static_cast<int>(SkColorGetB(*node.fill)));
            color = light > 128000 ? SK_ColorBLACK : SK_ColorWHITE;
        }
        art.title = make_label(dot ? std::string() : node.text, theme_, color, 1.0F, is_class);
        auto block = [&](const std::vector<std::string>& lines) {
            std::string text;
            for (const std::string& line : lines) {
                text += (text.empty() ? "" : "\n") + line;
            }
            return make_label(text, theme_, theme_.text_color, 0.95F, false, true);
        };
        if (is_class) {
            art.stereotype = make_label(node.stereotype, theme_, theme_.quote_color, 0.85F);
            art.attributes = block(node.attributes);
            art.methods = block(node.methods);
        }
        art_.push_back(std::move(art));
    }
    for (const Cluster& cluster : graph_.clusters) {
        titles_.push_back(
            make_label(cluster.title, theme_, theme_.chrome_accent_color, 0.95F, true));
    }
    for (const Edge& edge : graph_.edges) {
        edge_labels_.push_back(make_label(edge.text, theme_, theme_.text_color, 0.9F));
    }

    // A node named like a cluster stands for the cluster.
    alias_.assign(graph_.nodes.size(), false);
    std::vector<int> resolved(graph_.nodes.size());
    for (size_t n = 0; n < resolved.size(); ++n) {
        resolved[n] = static_cast<int>(n);
    }
    for (size_t c = 0; c < graph_.clusters.size(); ++c) {
        if (const auto at = graph_.ids.find(graph_.clusters[c].id); at != graph_.ids.end()) {
            alias_[static_cast<size_t>(at->second)] = true;
            resolved[static_cast<size_t>(at->second)] = cluster_item(static_cast<int>(c));
        }
    }
    for (const Edge& edge : graph_.edges) {
        ends_.emplace_back(resolved[static_cast<size_t>(edge.from)],
                           resolved[static_cast<size_t>(edge.to)]);
    }

    node_boxes_.resize(graph_.nodes.size(), SkRect::MakeEmpty());
    cluster_boxes_.resize(graph_.clusters.size(), SkRect::MakeEmpty());
    routes_.resize(graph_.edges.size());
    labels_at_.assign(graph_.edges.size(), std::nullopt);

    // Graphviz does not let a cluster have its own direction: our own layout
    // handles that case.
    const bool own_direction = std::ranges::any_of(graph_.clusters, [&](const Cluster& c) {
        return !c.direction.empty() && c.direction != graph_.direction;
    });
    std::optional<Geometry> placed;
    if (!own_direction) {
        placed = graphviz_layout(graph_, measures(), {ends_, alias_});
    }
    SkRect bounds = SkRect::MakeEmpty();
    if (placed) {
        node_boxes_ = std::move(placed->nodes);
        cluster_boxes_ = std::move(placed->clusters);
        cubic_ = true;
        for (size_t e = 0; e < placed->routes.size(); ++e) {
            routes_[e] = std::move(placed->routes[e].points);
            labels_at_[e] = placed->routes[e].label;
        }
    } else {
        if (!layout(-1, graph_.direction)) {
            return std::nullopt;
        }
        place(-1, {0.0F, 0.0F});
        if (!join_borders()) {
            return std::nullopt;
        }
    }

    // Total size and where the text of each edge goes.
    for (size_t n = 0; n < node_boxes_.size(); ++n) {
        bounds.join(node_boxes_[n]);
    }
    for (const SkRect& box : cluster_boxes_) {
        bounds.join(box);
    }
    std::vector<SkPoint> anchors;
    for (size_t e = 0; e < graph_.edges.size(); ++e) {
        const std::vector<SkPoint>& route = routes_[e];
        // With three points the edge is a quadratic: its centre, not the control point.
        const size_t mid = (route.size() - 1) / 2;
        const SkPoint at =
            labels_at_[e] ? *labels_at_[e]
            : route.size() == 3
                ? SkPoint{(route[0].x() + (2.0F * route[1].x()) + route[2].x()) * 0.25F,
                          (route[0].y() + (2.0F * route[1].y()) + route[2].y()) * 0.25F}
            : route.size() % 2 == 1 ? route[route.size() / 2]
                                    : SkPoint{(route[mid].x() + route[mid + 1].x()) * 0.5F,
                                              (route[mid].y() + route[mid + 1].y()) * 0.5F};
        anchors.push_back(at);
        for (const SkPoint p : route) {
            bounds.join(SkRect::MakeXYWH(p.x() - 8.0F, p.y() - 8.0F, 16.0F, 16.0F));
        }
        const Label& label = edge_labels_[e];
        if (!label.empty()) {
            bounds.join(SkRect::MakeXYWH(at.x() - (label.width * 0.5F) - 4.0F,
                                         at.y() - (label.height * 0.5F), label.width + 8.0F,
                                         label.height));
        }
    }
    bounds.outset(3.0F, 3.0F);
    const Label heading = make_label(graph_.title, theme_, theme_.heading_color, 1.05F, true);
    const float center = bounds.centerX();
    const float title_top = bounds.top() - heading.height - 6.0F;
    if (!heading.empty()) {
        bounds.join(SkRect::MakeXYWH(center - (heading.width * 0.5F), title_top, heading.width,
                                     heading.height));
    }

    SkPictureRecorder recorder;
    SkCanvas* canvas = recorder.beginRecording(SkRect::MakeWH(bounds.width(), bounds.height()));
    canvas->translate(-bounds.left(), -bounds.top());
    heading.draw_centered(canvas, center, title_top + (heading.height * 0.5F));
    // Outer clusters were declared before their children.
    for (size_t c = 0; c < graph_.clusters.size(); ++c) {
        const SkRect box = cluster_boxes_[c];
        canvas->drawRoundRect(box, 8.0F, 8.0F, fill_paint(theme_.table_stripe_color));
        canvas->drawRoundRect(box, 8.0F, 8.0F,
                              stroke_paint(theme_.diagram_border_color, 1.0F, true));
    }
    for (size_t e = 0; e < routes_.size(); ++e) {
        const Edge& edge = graph_.edges[e];
        const auto& route = routes_[e];
        SkPathBuilder path;
        path.moveTo(route.front());
        for (size_t i = 1; cubic_ && i + 2 < route.size(); i += 3) {
            path.cubicTo(route[i], route[i + 1], route[i + 2]);
        }
        for (size_t i = 1; !cubic_ && i + 1 < route.size(); ++i) {
            const SkPoint middle{(route[i].x() + route[i + 1].x()) * 0.5F,
                                 (route[i].y() + route[i + 1].y()) * 0.5F};
            path.quadTo(route[i], i + 2 == route.size() ? route[i + 1] : middle);
        }
        if (!cubic_ && route.size() == 2) {
            path.lineTo(route.back());
        }
        canvas->drawPath(path.detach(), stroke_paint(theme_.diagram_line_color,
                                                     edge.thick ? 3.0F : 1.4F, edge.dashed));
        draw_marker(canvas, edge.head, towards(route, true), route.back(), theme_);
        draw_marker(canvas, edge.tail, towards(route, false), route.front(), theme_);
    }
    // Titles go over the edges, so that none strikes them through.
    for (size_t c = 0; c < graph_.clusters.size(); ++c) {
        const Label& title = titles_[c];
        if (title.empty()) {
            continue;
        }
        const SkRect box = cluster_boxes_[c];
        const float y = box.top() + 6.0F + (title.height * 0.5F);
        const SkRect back =
            SkRect::MakeXYWH(box.centerX() - (title.width * 0.5F) - 4.0F, y - (title.height * 0.5F),
                             title.width + 8.0F, title.height);
        // The cluster fill is translucent: below it, the opaque background.
        canvas->drawRect(back, fill_paint(theme_.code_block_color));
        canvas->drawRect(back, fill_paint(theme_.table_stripe_color));
        title.draw_centered(canvas, box.centerX(), y);
    }
    for (size_t i = 0; i < graph_.nodes.size(); ++i) {
        if (!alias_[i]) {
            draw_node(canvas, graph_.nodes[i], art_[i], node_boxes_[i], theme_);
        }
    }
    auto tag = [&](const Label& label, SkPoint at) {
        canvas->drawRoundRect(
            SkRect::MakeXYWH(at.x() - (label.width * 0.5F) - 4.0F, at.y() - (label.height * 0.5F),
                             label.width + 8.0F, label.height),
            4.0F, 4.0F, fill_paint(theme_.code_block_color));
        label.draw_centered(canvas, at.x(), at.y());
    };
    for (size_t e = 0; e < routes_.size(); ++e) {
        if (!edge_labels_[e].empty()) {
            tag(edge_labels_[e], anchors[e]);
        }
        // Cardinalities, slightly away from their end.
        const auto& route = routes_[e];
        auto near = [&](const std::string& text, SkPoint end, SkPoint next) {
            SkVector d = next - end;
            if (!text.empty() && d.normalize()) {
                const Label label = make_label(text, theme_, theme_.quote_color, 0.85F);
                tag(label, end + SkVector{(d.x() * 20.0F) - (d.y() * 11.0F),
                                          (d.y() * 20.0F) + (d.x() * 11.0F)});
            }
        };
        near(graph_.edges[e].from_text, route.front(), towards(route, false));
        near(graph_.edges[e].to_text, route.back(), towards(route, true));
    }
    return Diagram{recorder.finishRecordingAsPicture(), bounds.width(), bounds.height()};
}

}  // namespace

namespace {

// "#abc" or "#aabbcc".
std::optional<SkColor> hex_color(std::string_view text) {
    if ((text.size() != 4 && text.size() != 7) || text[0] != '#') {
        return std::nullopt;
    }
    unsigned value = 0;
    for (const char c : text.substr(1)) {
        const int digit = c >= '0' && c <= '9'   ? c - '0'
                          : c >= 'a' && c <= 'f' ? c - 'a' + 10
                          : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                 : -1;
        if (digit < 0) {
            return std::nullopt;
        }
        value = (value << 4U) | static_cast<unsigned>(digit);
        if (text.size() == 4) {
            value = (value << 4U) | static_cast<unsigned>(digit);
        }
    }
    return static_cast<SkColor>(0xFF000000U | value);
}

// "fill:#f9f,stroke:#333,stroke-width:4px": what is not a colour is ignored.
void apply_style(Node& node, std::string_view style) {
    for (size_t at = 0; at < style.size();) {
        size_t end = style.find_first_of(",;", at);
        end = end == std::string_view::npos ? style.size() : end;
        const std::string_view part = style.substr(at, end - at);
        at = end + 1;
        const size_t colon = part.find(':');
        if (colon == std::string_view::npos) {
            continue;
        }
        const std::string key = trim(part.substr(0, colon));
        const auto value = hex_color(trim(part.substr(colon + 1)));
        if (!value) {
            continue;
        }
        if (key == "fill") {
            node.fill = value;
        } else if (key == "stroke") {
            node.stroke = value;
        } else if (key == "color") {
            node.color = value;
        }
    }
}

}  // namespace

void apply_styles(Graph& graph) {
    const auto fallback = graph.class_styles.find("default");
    for (Node& node : graph.nodes) {
        if (fallback != graph.class_styles.end()) {
            apply_style(node, fallback->second);
        }
        for (const std::string& name : node.classes) {
            if (const auto found = graph.class_styles.find(name);
                found != graph.class_styles.end()) {
                apply_style(node, found->second);
            }
        }
        apply_style(node, node.style);
    }
}

std::optional<Diagram> draw_graph(const Graph& graph, const Theme& theme) {
    if (graph.nodes.empty() || graph.nodes.size() > kMaxNodes || graph.edges.size() > kMaxEdges) {
        return std::nullopt;
    }
    return Composer(graph, theme).run();
}

}  // namespace vellum::render::diagram
