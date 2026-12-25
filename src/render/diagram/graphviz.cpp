// SPDX-License-Identifier: MIT
// Graph placement with Graphviz (the "dot" engine).
#include "render/diagram/geometry.h"

#ifndef VELLUM_ENABLE_GRAPHVIZ

namespace vellum::render::diagram {
std::optional<Geometry> graphviz_layout(const Graph& /*graph*/, const Measures& /*measures*/,
                                        const Ends& /*ends*/) {
    return std::nullopt;
}
}  // namespace vellum::render::diagram

#else

#include <graphviz/cgraph.h>
#include <graphviz/gvc.h>

#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

#ifdef VELLUM_BUNDLED_GRAPHVIZ
// Static linking: the "dot" engine is registered by hand.
extern "C" gvplugin_library_t gvplugin_dot_layout_LTX_library;
#endif

namespace vellum::render::diagram {

namespace {

// Graphviz works in points (72 per inch); here a point is a pixel.
std::string inches(float pixels) {
    char text[32];
    const int hundredths = static_cast<int>(std::lround(pixels / 72.0F * 10000.0F));
    std::snprintf(text, sizeof(text), "%d.%04d", hundredths / 10000, hundredths % 10000);
    return text;
}

void set(void* object, const char* name, const std::string& value) {
    agsafeset(object, const_cast<char*>(name), value.c_str(), "");
}

// Reserves the exact room of a text that will be drawn later.
void set_box_label(Agraph_t* graph, void* object, SkSize size) {
    const std::string html =
        "<TABLE BORDER=\"0\" CELLPADDING=\"0\" CELLSPACING=\"0\" "
        "FIXEDSIZE=\"TRUE\" WIDTH=\"" +
        std::to_string(static_cast<int>(std::ceil(size.width()) + 8)) + "\" HEIGHT=\"" +
        std::to_string(static_cast<int>(std::ceil(size.height()) + 2)) +
        "\"><TR><TD></TD></TR></TABLE>";
    char* label = agstrdup_html(graph, html.c_str());
    agsafeset(object, const_cast<char*>("label"), label, "");
    agstrfree(graph, label, true);
}

const char* shape_of(Shape shape) {
    switch (shape) {
        case Shape::Diamond:
            return "diamond";
        case Shape::Circle:
        case Shape::Start:
        case Shape::End:
            return "circle";
        default:
            return "box";
    }
}

// Graphviz reads numbers in the system format: here, always with a point.
class PointDecimals {
   public:
#ifdef _WIN32
    PointDecimals() : mode_(_configthreadlocale(_ENABLE_PER_THREAD_LOCALE)) {
        previous_ = std::setlocale(LC_NUMERIC, nullptr);
        std::setlocale(LC_NUMERIC, "C");
    }
    ~PointDecimals() {
        std::setlocale(LC_NUMERIC, previous_.c_str());
        _configthreadlocale(mode_);
    }
#else
    PointDecimals() : c_(newlocale(LC_NUMERIC_MASK, "C", nullptr)) {
        if (c_ != nullptr) {
            previous_ = uselocale(c_);
        }
    }
    ~PointDecimals() {
        if (c_ != nullptr) {
            uselocale(previous_);
            freelocale(c_);
        }
    }
#endif
    PointDecimals(const PointDecimals&) = delete;
    PointDecimals& operator=(const PointDecimals&) = delete;

   private:
#ifdef _WIN32
    int mode_;
    std::string previous_;
#else
    locale_t c_;
    locale_t previous_ = nullptr;
#endif
};

struct Context {
    GVC_t* gvc = nullptr;
    Context() {
        agseterr(AGMAX);  // internal warnings are of no interest
        gvc = gvContext();
#ifdef VELLUM_BUNDLED_GRAPHVIZ
        if (gvc != nullptr) {
            gvAddLibrary(gvc, &gvplugin_dot_layout_LTX_library);
        }
#endif
    }
    ~Context() {
        if (gvc != nullptr) {
            gvFreeContext(gvc);
        }
    }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
};

}  // namespace

std::optional<Geometry> graphviz_layout(const Graph& graph, const Measures& measures,
                                        const Ends& ends) {
    static const Context shared;
    GVC_t* const context = shared.gvc;
    const PointDecimals decimals;
    if (context == nullptr) {
        return std::nullopt;
    }
    std::string name = "g";
    const std::unique_ptr<Agraph_t, int (*)(Agraph_t*)> owner(
        agopen(name.data(), Agdirected, nullptr), agclose);
    Agraph_t* const g = owner.get();
    if (g == nullptr) {
        return std::nullopt;
    }
    const std::string& d = graph.direction;
    set(g, "rankdir", d == "LR" || d == "RL" || d == "BT" ? d : "TB");
    set(g, "compound", "true");
    set(g, "nodesep", inches(36.0F));
    set(g, "ranksep", inches(44.0F));

    // Clusters: a parent is always declared before its children.
    std::vector<Agraph_t*> clusters;
    std::vector<Agnode_t*> anchors(graph.clusters.size(), nullptr);  // one node of each cluster
    for (size_t c = 0; c < graph.clusters.size(); ++c) {
        const int parent = graph.clusters[c].parent;
        std::string id = "cluster_" + std::to_string(c);
        Agraph_t* sub =
            agsubg(parent < 0 ? g : clusters[static_cast<size_t>(parent)], id.data(), 1);
        set_box_label(g, sub, measures.titles[c]);
        set(sub, "margin", "16");
        clusters.push_back(sub);
    }
    std::vector<Agnode_t*> nodes(graph.nodes.size(), nullptr);
    for (size_t n = 0; n < graph.nodes.size(); ++n) {
        if (ends.alias[n]) {
            continue;
        }
        const int cluster = graph.nodes[n].cluster;
        std::string id = "n" + std::to_string(n);
        Agnode_t* node =
            agnode(cluster < 0 ? g : clusters[static_cast<size_t>(cluster)], id.data(), 1);
        set(node, "shape", shape_of(graph.nodes[n].shape));
        set(node, "fixedsize", "true");
        set(node, "width", inches(measures.nodes[n].width()));
        set(node, "height", inches(measures.nodes[n].height()));
        set(node, "label", "");
        nodes[n] = node;
        for (int up = cluster; up >= 0; up = graph.clusters[static_cast<size_t>(up)].parent) {
            anchors[static_cast<size_t>(up)] = node;
        }
    }
    for (size_t c = 0; c < graph.clusters.size(); ++c) {
        if (anchors[c] == nullptr) {  // empty cluster: something has to occupy it
            std::string id = "empty" + std::to_string(c);
            anchors[c] = agnode(clusters[c], id.data(), 1);
            set(anchors[c], "label", "");
            set(anchors[c], "style", "invis");
        }
    }

    std::vector<Agedge_t*> edges;
    bool ok = true;
    for (size_t e = 0; e < graph.edges.size(); ++e) {
        const auto [a, b] = ends.edges[e];
        const auto node_of = [&](int item) {
            return item >= 0 ? nodes[static_cast<size_t>(item)]
                             : anchors[static_cast<size_t>(-2 - item)];
        };
        // A cluster cannot be joined with something it contains.
        const auto inside = [&](int item, int group) {
            const auto g_index = -2 - group;
            int up = item >= 0 ? graph.nodes[static_cast<size_t>(item)].cluster : -2 - item;
            for (; up >= 0; up = graph.clusters[static_cast<size_t>(up)].parent) {
                if (up == g_index) {
                    return true;
                }
            }
            return false;
        };
        if ((a < 0 && inside(b, a)) || (b < 0 && inside(a, b))) {
            ok = false;
            break;
        }
        std::string id = "e" + std::to_string(e);
        Agedge_t* edge = agedge(g, node_of(a), node_of(b), id.data(), 1);
        set(edge, "arrowhead", "none");
        set(edge, "arrowtail", "none");
        if (a < 0) {
            set(edge, "ltail", "cluster_" + std::to_string(-2 - a));
        }
        if (b < 0) {
            set(edge, "lhead", "cluster_" + std::to_string(-2 - b));
        }
        if (!measures.edge_labels[e].isEmpty()) {
            set_box_label(g, edge, measures.edge_labels[e]);
        }
        // With cardinalities at the ends the layers are spaced further apart.
        if (!graph.edges[e].from_text.empty() || !graph.edges[e].to_text.empty()) {
            set(edge, "minlen", "2");
        }
        edges.push_back(edge);
    }

    std::optional<Geometry> result;
    if (ok && gvLayout(context, g, "dot") == 0) {
        // Declared after `owner`: the layout is released before the graph.
        const auto free_layout = [context](Agraph_t* graph_with_layout) {
            gvFreeLayout(context, graph_with_layout);
        };
        const std::unique_ptr<Agraph_t, decltype(free_layout)> layout(g, free_layout);
        Geometry geometry;
        const double top = GD_bb(g).UR.y;  // the Graphviz Y axis points up
        const auto point = [top](pointf p) {
            return SkPoint{static_cast<float>(p.x), static_cast<float>(top - p.y)};
        };
        for (size_t n = 0; n < graph.nodes.size(); ++n) {
            if (nodes[n] == nullptr) {
                geometry.nodes.push_back(SkRect::MakeEmpty());
                continue;
            }
            const SkPoint c = point(ND_coord(nodes[n]));
            const SkSize size = measures.nodes[n];
            geometry.nodes.push_back(SkRect::MakeXYWH(c.x() - (size.width() / 2.0F),
                                                      c.y() - (size.height() / 2.0F), size.width(),
                                                      size.height()));
        }
        for (Agraph_t* cluster : clusters) {
            const boxf box = GD_bb(cluster);
            const SkPoint a = point({box.LL.x, box.UR.y});
            const SkPoint b = point({box.UR.x, box.LL.y});
            geometry.clusters.push_back(SkRect::MakeLTRB(a.x(), a.y(), b.x(), b.y()));
        }
        for (Agedge_t* edge : edges) {
            Route route;
            route.cubic = true;
            const splines* spline = ED_spl(edge);
            for (size_t i = 0; spline != nullptr && i < spline->size; ++i) {
                const bezier& part = spline->list[i];
                for (size_t k = 0; k < part.size; ++k) {
                    // Consecutive segments share the joining point.
                    if (i == 0 || k > 0) {
                        route.points.push_back(point(part.list[k]));
                    }
                }
            }
            if (ED_label(edge) != nullptr) {
                route.label = point(ED_label(edge)->pos);
            }
            ok = ok && route.points.size() >= 4;
            geometry.routes.push_back(std::move(route));
        }
        if (ok) {
            result = std::move(geometry);
        }
    }
    return result;
}

}  // namespace vellum::render::diagram

#endif
