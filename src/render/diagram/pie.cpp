// SPDX-License-Identifier: MIT
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "include/core/SkPictureRecorder.h"
#include "render/diagram/common.h"

namespace vellum::render::diagram {

std::optional<Diagram> pie(const std::vector<std::string>& lines, const Theme& theme) {
    std::string title;
    std::vector<std::pair<std::string, double>> slices;
    double total = 0.0;
    for (size_t i = 0; i < lines.size(); ++i) {
        std::string line = i == 0 ? trim(std::string_view(lines[0]).substr(3)) : lines[i];
        if (line.starts_with("showData")) {
            line = trim(std::string_view(line).substr(8));
        }
        if (line.empty()) {
            continue;
        }
        if (line.starts_with("title ")) {
            title = trim(std::string_view(line).substr(6));
            continue;
        }
        const size_t colon = line.rfind(':');
        if (line.front() != '"' || colon == std::string::npos) {
            return std::nullopt;
        }
        const std::string number = trim(std::string_view(line).substr(colon + 1));
        char* end = nullptr;
        const double value = std::strtod(number.c_str(), &end);
        if (end == number.c_str() || *end != '\0' || !std::isfinite(value) || value < 0.0) {
            return std::nullopt;
        }
        slices.emplace_back(clean_label(std::string_view(line).substr(0, colon)), value);
        total += value;
    }
    if (slices.empty() || slices.size() > 40 || !(total > 0.0) || !std::isfinite(total)) {
        return std::nullopt;
    }

    std::vector<Label> legend;
    float legend_width = 0.0F;
    for (const auto& [name, value] : slices) {
        char percent[32];
        std::snprintf(percent, sizeof(percent), "  %.1f %%", 100.0 * value / total);
        legend.push_back(make_label(name + percent, theme, theme.text_color));
        legend_width = std::max(legend_width, legend.back().width);
    }
    const Label heading = make_label(title, theme, theme.heading_color, 1.15F, true);

    constexpr float kRadius = 100.0F;
    constexpr float kRow = 26.0F;
    const float top = heading.empty() ? 0.0F : heading.height + 16.0F;
    const float body = std::max(2.0F * kRadius, kRow * static_cast<float>(slices.size()));
    const float width = std::max((2.0F * kRadius) + 40.0F + 22.0F + legend_width, heading.width);
    const float height = top + body;

    SkPictureRecorder recorder;
    SkCanvas* canvas = recorder.beginRecording(SkRect::MakeWH(width, height));
    heading.draw_centered(canvas, width * 0.5F, heading.height * 0.5F);

    const SkRect circle =
        SkRect::MakeXYWH(0.0F, top + (body * 0.5F) - kRadius, 2.0F * kRadius, 2.0F * kRadius);
    float angle = -90.0F;
    const float legend_x = (2.0F * kRadius) + 40.0F;
    float y = top + ((body - (kRow * static_cast<float>(slices.size()))) * 0.5F) + (kRow * 0.5F);
    for (size_t i = 0; i < slices.size(); ++i) {
        const SkColor color = theme.chart_colors[i % theme.chart_colors.size()];
        const auto sweep = static_cast<float>(360.0 * slices[i].second / total);
        canvas->drawArc(circle, angle, sweep, true, fill_paint(color));
        if (slices.size() > 1) {
            canvas->drawArc(circle, angle, sweep, true, stroke_paint(theme.code_block_color, 2.0F));
        }
        angle += sweep;
        canvas->drawRoundRect(SkRect::MakeXYWH(legend_x, y - 6.0F, 12.0F, 12.0F), 3.0F, 3.0F,
                              fill_paint(color));
        legend[i].draw_centered(canvas, legend_x + 22.0F + (legend[i].width * 0.5F), y);
        y += kRow;
    }
    return Diagram{recorder.finishRecordingAsPicture(), width, height};
}

}  // namespace vellum::render::diagram
