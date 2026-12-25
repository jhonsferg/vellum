// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Native drawing of diagram code blocks. */

#include <optional>
#include <string_view>

#include "include/core/SkPicture.h"
#include "render/theme.h"

namespace vellum::render::diagram {

/// @brief A drawn diagram.
struct Diagram {
    sk_sp<SkPicture> picture;  ///< Recorded drawing.
    float width = 0.0F;        ///< natural size
    float height = 0.0F;       ///< Natural height.
};

/// @brief Whether a code block of this language is drawn as a diagram.
[[nodiscard]] bool is_diagram_language(std::string_view language);

/// @brief Draws natively Mermaid (flowchart, stateDiagram, classDiagram,
/// sequenceDiagram, pie, gantt, erDiagram, mindmap), DOT, and PlantUML sequence
/// and class diagrams.
///
/// Returns nullopt on anything it does not understand: showing the code is
/// better than a wrong diagram.
[[nodiscard]] std::optional<Diagram> build(std::string_view language, std::string_view source,
                                           const Theme& theme);

}  // namespace vellum::render::diagram
