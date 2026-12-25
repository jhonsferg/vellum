// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Graph shared by flowcharts, state and class diagrams (internal). */

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "render/diagram/common.h"

namespace vellum::render::diagram {

/// @brief Node outline.
enum class Shape {
    Rect,
    Round,
    Stadium,
    Diamond,
    Circle,
    Hexagon,
    Database,
    Start,
    End,
    Class,
    Bar
};

// Decoration of an edge end.
/// @brief Decoration of an edge end.
enum class Marker { None, Arrow, Triangle, Diamond, FilledDiamond };

/// @brief Node of a graph.
struct Node {
    std::string text;           ///< Label.
    Shape shape = Shape::Rect;  ///< Outline shape.
    int cluster = -1;           ///< cluster that contains it
    // "style" and "classDef".
    std::vector<std::string> classes;  ///< Style classes.
    std::string style;                 ///< Inline style.
    std::optional<SkColor> fill;       ///< Fill colour, if set.
    std::optional<SkColor> stroke;     ///< Border colour, if set.
    std::optional<SkColor> color;      ///< Text colour, if set.
    // Classes only.
    std::string stereotype;               ///< Class stereotype.
    std::vector<std::string> attributes;  ///< Class attributes.
    std::vector<std::string> methods;     ///< Class methods.
};

/// @brief Group of nodes.
struct Cluster {
    std::string id;         ///< Identifier.
    std::string title;      ///< Title.
    int parent = -1;        ///< Enclosing cluster, or -1.
    std::string direction;  ///< empty: that of the diagram
};

/// @brief Connection between two nodes.
struct Edge {
    int from = 0;                 ///< Source node, or encoded cluster.
    int to = 0;                   ///< Target node, or encoded cluster.
    std::string text;             ///< Label.
    Marker head = Marker::Arrow;  ///< at `to`
    Marker tail = Marker::None;   ///< at `from`
    bool dashed = false;          ///< Dashed line.
    bool thick = false;           ///< Thick line.
    std::string from_text;        ///< cardinalities
    std::string to_text;          ///< Cardinality at the target.
};

/// @brief A whole diagram graph.
struct Graph {
    std::vector<Node> nodes;                      ///< Nodes.
    std::vector<Edge> edges;                      ///< Edges.
    std::vector<Cluster> clusters;                ///< Clusters.
    std::string title;                            ///< Diagram title.
    std::map<std::string, int, std::less<>> ids;  ///< Node index by identifier.
    std::string direction = "TD";                 ///< Flow direction.
    /// @brief Styles of the declared classes.
    std::map<std::string, std::string, std::less<>> class_styles;
    int open = -1;  ///< cluster being read

    // Finds or creates the node; inside a cluster it becomes part of it.
    /// @brief Index of the node `id`, creating it if needed.
    int node(const std::string& id) {
        const auto [at, added] = ids.try_emplace(id, static_cast<int>(nodes.size()));
        if (added) {
            Node fresh;
            fresh.text = id;
            nodes.push_back(std::move(fresh));
        }
        Node& found = nodes[static_cast<size_t>(at->second)];
        if (found.cluster < 0) {
            found.cluster = open;
        }
        return at->second;
    }

    /// @brief Opens a cluster.
    void open_cluster(const std::string& id, const std::string& heading) {
        clusters.push_back({id, heading, open, {}});
        open = static_cast<int>(clusters.size()) - 1;
    }

    /// @brief Closes the current cluster; false if none is open.
    bool close_cluster() {
        if (open < 0) {
            return false;
        }
        open = clusters[static_cast<size_t>(open)].parent;
        return true;
    }
};

// Turns "style", "class" and "classDef" into the colours of each node.
void apply_styles(Graph& graph);  ///< Resolves the colours of every node.

// Arranges the graph in layers (each cluster on its own) and draws it.
/// @brief Lays out and draws the graph.
std::optional<Diagram> draw_graph(const Graph& graph, const Theme& theme);

}  // namespace vellum::render::diagram
