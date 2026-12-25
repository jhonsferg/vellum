// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Result of placing a graph, whether by Graphviz or by our own layout. */

#include <utility>
#include <vector>

#include "include/core/SkPoint.h"
#include "include/core/SkRect.h"
#include "include/core/SkSize.h"
#include "render/diagram/graph.h"

namespace vellum::render::diagram {

/// @brief Path of one edge.
struct Route {
    std::vector<SkPoint> points;   ///< Points of the path.
    bool cubic = false;            ///< Bézier curves: 1 + 3n points
    std::optional<SkPoint> label;  ///< Position of the label, if any.
};

/// @brief Placement of a whole graph.
struct Geometry {
    std::vector<SkRect> nodes;     ///< Box of each node.
    std::vector<SkRect> clusters;  ///< Box of each cluster.
    std::vector<Route> routes;     ///< one per edge
};

// Sizes of what has to be placed.
/// @brief Sizes given to the layout.
struct Measures {
    std::vector<SkSize> nodes;        ///< Size of each node.
    std::vector<SkSize> titles;       ///< title of each cluster
    std::vector<SkSize> edge_labels;  ///< empty: no text
};

// An edge end is a node (>= 0) or a cluster (-2 - index).
/// @brief Resolved edge ends.
struct Ends {
    std::vector<std::pair<int, int>> edges;  ///< Source and target of each edge.
    std::vector<bool> alias;                 ///< nodes that actually name a cluster
};

// nullopt if Graphviz is not available or does not serve this graph.
/// @brief Places a graph with Graphviz.
std::optional<Geometry> graphviz_layout(const Graph& graph, const Measures& measures,
                                        const Ends& ends);

}  // namespace vellum::render::diagram
