// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Utilities shared by the diagram types (internal). */

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "include/core/SkCanvas.h"
#include "include/core/SkPaint.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "render/diagram/diagram.h"

namespace vellum::render::diagram {

// Limits so that a hostile document cannot block the interface.
constexpr size_t kMaxSource = 16U * 1024U;  ///< Longest diagram source accepted, in bytes.
constexpr size_t kMaxNodes = 150;           ///< Most nodes accepted.
constexpr size_t kMaxEdges = 300;           ///< Most edges accepted.
constexpr size_t kMaxClusters = 40;         ///< Most clusters accepted.
// std::regex recurses and backtracks: long lines are rejected.
constexpr size_t kMaxLine = 400;  ///< Longest line accepted.

// Text already laid out (centred, line breaks allowed).
/// @brief Laid-out text of a diagram.
struct Label {
    std::unique_ptr<skia::textlayout::Paragraph> paragraph;  ///< Paragraph.
    float width = 0.0F;                                      ///< Width.
    float height = 0.0F;                                     ///< Height.

    /// @brief Whether there is no text.
    [[nodiscard]] bool empty() const { return paragraph == nullptr; }
    /// @brief Draws the text centred on (x, y).
    void draw_centered(SkCanvas* canvas, float x, float y) const {
        if (paragraph) {
            paragraph->paint(canvas, x - (width * 0.5F), y - (height * 0.5F));
        }
    }
};

/// @brief Lays out a diagram text.
Label make_label(const std::string& text, const Theme& theme, SkColor color, float scale = 1.0F,
                 bool bold = false, bool left = false);

SkPaint fill_paint(SkColor color);  ///< Fill paint of a colour.
/// @brief Stroke paint of a colour.
SkPaint stroke_paint(SkColor color, float width = 1.4F, bool dashed = false);
// Arrow head at `tip`, oriented from `from`.
/// @brief Draws an arrow head.
void arrow_head(SkCanvas* canvas, SkPoint from, SkPoint tip, SkColor color, bool filled = true);

std::string trim(std::string_view text);  ///< Text without surrounding spaces.
// Removes quotes and turns <br> and \n into line breaks.
std::string clean_label(std::string_view text);  ///< Label without quotes, with line breaks.
// Lines without extra spaces (repeats collapsed), without blank ones or
// comments.
std::vector<std::string> lines_of(std::string_view source);  ///< Meaningful lines of a source.

/// @brief Draws a Mermaid flowchart.
std::optional<Diagram> flowchart(const std::vector<std::string>& lines, const Theme& theme);
/// @brief Draws a state diagram.
std::optional<Diagram> state(const std::vector<std::string>& lines, const Theme& theme);
/// @brief Draws a sequence diagram.
std::optional<Diagram> sequence(const std::vector<std::string>& lines, const Theme& theme,
                                bool plantuml);
/// @brief Draws a class diagram.
std::optional<Diagram> class_diagram(const std::vector<std::string>& lines, const Theme& theme);
/// @brief Draws a PlantUML activity diagram.
std::optional<Diagram> activity(const std::vector<std::string>& lines, const Theme& theme);
/// @brief Draws a Gantt chart.
std::optional<Diagram> gantt(const std::vector<std::string>& lines, const Theme& theme);
/// @brief Draws an entity-relationship diagram.
std::optional<Diagram> er(const std::vector<std::string>& lines, const Theme& theme);
/// @brief Draws a mind map from the source with its indentation.
std::optional<Diagram> mindmap(std::string_view source, const Theme& theme);
std::optional<Diagram> dot(std::string_view source, const Theme& theme);  ///< Draws a DOT graph.
/// @brief Draws a pie chart.
std::optional<Diagram> pie(const std::vector<std::string>& lines, const Theme& theme);

}  // namespace vellum::render::diagram
