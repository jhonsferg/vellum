// SPDX-License-Identifier: MIT
#include "render/diagram/diagram.h"

#include <algorithm>
#include <cmath>
#include <mutex>

#include "include/core/SkPathBuilder.h"
#include "include/effects/SkDashPathEffect.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "render/diagram/common.h"
#include "render/fonts.h"

namespace vellum::render::diagram {

namespace textlayout = skia::textlayout;

Label make_label(const std::string& text, const Theme& theme, SkColor color, float scale, bool bold,
                 bool left) {
    Label label;
    if (text.empty()) {
        return label;
    }
    textlayout::TextStyle style;
    style.setColor(color);
    style.setFontSize(theme.base_font_size * 0.875F * scale);
    style.setFontFamilies({SkString(theme.proportional_font_family.c_str())});
    if (bold) {
        style.setFontStyle(SkFontStyle::Bold());
    }
    textlayout::ParagraphStyle paragraph_style;
    paragraph_style.setTextStyle(style);
    paragraph_style.setTextAlign(left ? textlayout::TextAlign::kLeft
                                      : textlayout::TextAlign::kCenter);
    auto builder = textlayout::ParagraphBuilder::make(paragraph_style, shared_font_collection(),
                                                      shared_unicode());
    builder->addText(text.data(), text.size());
    label.paragraph = builder->Build();
    label.paragraph->layout(260.0F);
    label.width = std::ceil(std::min(label.paragraph->getMaxIntrinsicWidth() + 1.0F, 260.0F));
    label.paragraph->layout(label.width);
    label.height = label.paragraph->getHeight();
    return label;
}

SkPaint fill_paint(SkColor color) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(color);
    return paint;
}

SkPaint stroke_paint(SkColor color, float width, bool dashed) {
    SkPaint paint = fill_paint(color);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(width);
    if (dashed) {
        const SkScalar intervals[] = {5.0F, 4.0F};
        paint.setPathEffect(SkDashPathEffect::Make(intervals, 0.0F));
    }
    return paint;
}

void arrow_head(SkCanvas* canvas, SkPoint from, SkPoint tip, SkColor color, bool filled) {
    SkVector direction = tip - from;
    if (!direction.normalize()) {
        return;
    }
    const SkVector side{-direction.y() * 4.5F, direction.x() * 4.5F};
    const SkPoint base = tip - SkVector{direction.x() * 9.0F, direction.y() * 9.0F};
    SkPathBuilder path;
    path.moveTo(base + side);
    path.lineTo(tip);
    path.lineTo(base - side);
    if (filled) {
        path.close();
        canvas->drawPath(path.detach(), fill_paint(color));
    } else {
        canvas->drawPath(path.detach(), stroke_paint(color));
    }
}

std::string trim(std::string_view text) {
    const size_t first = text.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) {
        return {};
    }
    const size_t last = text.find_last_not_of(" \t\r");
    return std::string(text.substr(first, last - first + 1));
}

std::string clean_label(std::string_view text) {
    std::string out = trim(text);
    if (out.size() >= 2 && out.front() == '"' && out.back() == '"') {
        out = out.substr(1, out.size() - 2);
    }
    for (const std::string_view token : {"<br/>", "<br />", "<br>", "\\n"}) {
        for (size_t at = out.find(token); at != std::string::npos; at = out.find(token, at + 1)) {
            out.replace(at, token.size(), "\n");
        }
    }
    return out;
}

std::vector<std::string> lines_of(std::string_view source) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= source.size()) {
        const size_t end = std::min(source.find('\n', start), source.size());
        std::string line = trim(source.substr(start, end - start));
        std::ranges::replace(line, '\t', ' ');
        line.erase(std::unique(line.begin(), line.end(),
                               [](char a, char b) { return a == ' ' && b == ' '; }),
                   line.end());
        if (!line.empty() && !line.starts_with("%%") && !line.starts_with("'")) {
            lines.push_back(std::move(line));
        }
        start = end + 1;
    }
    return lines;
}

bool is_diagram_language(std::string_view language) {
    return language == "mermaid" || language == "plantuml" || language == "puml" ||
           language == "dot" || language == "graphviz";
}

namespace {

std::optional<Diagram> compose(std::string_view language, std::string_view source,
                               const Theme& theme) {
    if (!is_diagram_language(language) || source.size() > kMaxSource) {
        return std::nullopt;
    }
    if (language == "dot" || language == "graphviz") {
        return dot(source, theme);
    }
    const std::vector<std::string> lines = lines_of(source);
    if (lines.empty() ||
        std::ranges::any_of(lines, [](const std::string& l) { return l.size() > kMaxLine; })) {
        return std::nullopt;
    }
    if (language != "mermaid") {
        if (std::ranges::any_of(lines, [](const std::string& l) {
                return l == "start" || l.starts_with(':') || l.starts_with("if (");
            })) {
            return activity(lines, theme);
        }
        // "->" is ambiguous: try it as a sequence diagram, then as a class diagram.
        if (std::optional<Diagram> drawn = sequence(lines, theme, true)) {
            return drawn;
        }
        return class_diagram(lines, theme);
    }
    const std::string kind = lines.front().substr(0, lines.front().find_first_of(" \t;"));
    if (kind == "graph" || kind == "flowchart") {
        return flowchart(lines, theme);
    }
    if (kind == "stateDiagram" || kind == "stateDiagram-v2") {
        return state(lines, theme);
    }
    if (kind == "sequenceDiagram") {
        return sequence(lines, theme, false);
    }
    if (kind == "classDiagram") {
        return class_diagram(lines, theme);
    }
    if (kind == "gantt") {
        return gantt(lines, theme);
    }
    if (kind == "erDiagram") {
        return er(lines, theme);
    }
    if (kind == "mindmap") {
        return mindmap(source, theme);
    }
    if (kind == "pie") {
        return pie(lines, theme);
    }
    return std::nullopt;
}

}  // namespace

// Editing lays the document out again on every key: unchanged diagrams are
// reused.
std::optional<Diagram> build(std::string_view language, std::string_view source,
                             const Theme& theme) {
    struct Entry {
        std::string key;
        std::optional<Diagram> drawn;
    };
    constexpr size_t kEntries = 64;
    static std::mutex mutex;
    static std::vector<Entry> cache;  // least recently used at the end
    static Theme cached_theme;

    const std::scoped_lock lock(mutex);
    Theme looks = theme;
    looks.margin_x = cached_theme.margin_x;  // the margin does not change a diagram
    if (!(looks == cached_theme)) {
        cache.clear();
        cached_theme = looks;
    }
    std::string key(language);
    key += '\n';
    key += source.substr(0, kMaxSource + 1);
    if (const auto found = std::ranges::find(cache, key, &Entry::key); found != cache.end()) {
        std::rotate(found, found + 1, cache.end());
        return cache.back().drawn;
    }
    if (cache.size() >= kEntries) {
        cache.erase(cache.begin());
    }
    cache.push_back({std::move(key), compose(language, source, theme)});
    return cache.back().drawn;
}

}  // namespace vellum::render::diagram
