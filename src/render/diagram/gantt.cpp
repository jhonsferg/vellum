// SPDX-License-Identifier: MIT
// Mermaid Gantt diagrams (YYYY-MM-DD dates).
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>

#include "include/core/SkPathBuilder.h"
#include "include/core/SkPictureRecorder.h"
#include "render/diagram/common.h"

namespace vellum::render::diagram {

namespace {

constexpr size_t kMaxTasks = 100;
constexpr double kMaxSpan = 3660.0;  // days

struct Task {
    std::string name;
    size_t section = 0;
    double start = 0.0;  // days since 1970
    double end = 0.0;
    bool done = false;
    bool active = false;
    bool critical = false;
    bool milestone = false;
};

bool integer(std::string_view s, int& out) {
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), out);
    return !s.empty() && error == std::errc() && end == s.data() + s.size();
}

std::optional<double> date(std::string_view s) {
    int y = 0;
    int m = 0;
    int d = 0;
    if (s.size() != 10 || s[4] != '-' || s[7] != '-' || !integer(s.substr(0, 4), y) ||
        !integer(s.substr(5, 2), m) || !integer(s.substr(8, 2), d) || y < 1900) {
        return std::nullopt;
    }
    const std::chrono::year_month_day day{std::chrono::year(y),
                                          std::chrono::month(static_cast<unsigned>(m)),
                                          std::chrono::day(static_cast<unsigned>(d))};
    if (!day.ok()) {
        return std::nullopt;
    }
    return static_cast<double>(std::chrono::sys_days(day).time_since_epoch().count());
}

// "3d", "2w", "12h"
std::optional<double> duration(std::string_view s) {
    int amount = 0;
    if (s.size() < 2 || !integer(s.substr(0, s.size() - 1), amount) || amount < 0 ||
        amount > 100000) {
        return std::nullopt;
    }
    switch (s.back()) {
        case 'd':
            return amount;
        case 'w':
            return amount * 7.0;
        case 'h':
            return amount / 24.0;
        default:
            return std::nullopt;
    }
}

std::string day_text(double days) {
    const std::chrono::year_month_day day{
        std::chrono::sys_days(std::chrono::days(static_cast<int>(days)))};
    char text[16];
    std::snprintf(text, sizeof(text), "%02u/%02u", static_cast<unsigned>(day.day()),
                  static_cast<unsigned>(day.month()));
    return text;
}

}  // namespace

std::optional<Diagram> gantt(const std::vector<std::string>& lines, const Theme& theme) {
    std::string title;
    std::vector<std::string> sections{""};
    std::vector<Task> tasks;
    std::map<std::string, size_t, std::less<>> ids;
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        if (line.starts_with("title ")) {
            title = trim(std::string_view(line).substr(6));
        } else if (line.starts_with("section ")) {
            sections.push_back(trim(std::string_view(line).substr(8)));
        } else if (line.starts_with("dateFormat ")) {
            if (trim(std::string_view(line).substr(11)) != "YYYY-MM-DD") {
                return std::nullopt;
            }
        } else if (line.starts_with("axisFormat ") || line.starts_with("todayMarker ") ||
                   line.starts_with("tickInterval ")) {
            continue;
        } else {
            const size_t colon = line.find(':');
            if (colon == std::string::npos) {
                return std::nullopt;  // includes "excludes": it would change the dates
            }
            Task task;
            task.name = trim(std::string_view(line).substr(0, colon));
            task.section = sections.size() - 1;
            std::vector<std::string> fields;
            for (size_t from = colon + 1; from <= line.size();) {
                size_t comma = line.find(',', from);
                comma = comma == std::string::npos ? line.size() : comma;
                fields.push_back(trim(std::string_view(line).substr(from, comma - from)));
                from = comma + 1;
            }
            std::erase_if(fields, [&task](const std::string& f) {
                task.done |= f == "done";
                task.active |= f == "active";
                task.critical |= f == "crit";
                task.milestone |= f == "milestone";
                return f == "done" || f == "active" || f == "crit" || f == "milestone";
            });
            if (fields.empty() || fields.size() > 3) {
                return std::nullopt;
            }
            const std::string id = fields.size() == 3 ? fields[0] : std::string();
            std::optional<double> start;
            if (fields.size() == 1) {
                if (!tasks.empty()) {
                    start = tasks.back().end;
                }
            } else {
                const std::string& from = fields[fields.size() - 2];
                if (from.starts_with("after ")) {
                    for (size_t at = 6; at < from.size();) {
                        size_t space = from.find(' ', at);
                        space = space == std::string::npos ? from.size() : space;
                        const auto other = ids.find(from.substr(at, space - at));
                        if (other == ids.end()) {
                            return std::nullopt;
                        }
                        start = std::max(start.value_or(0.0), tasks[other->second].end);
                        at = space + 1;
                    }
                } else {
                    start = date(from);
                }
            }
            if (!start) {
                return std::nullopt;
            }
            task.start = *start;
            if (const auto length = duration(fields.back())) {
                task.end = *start + *length;
            } else if (const auto until = date(fields.back())) {
                task.end = *until;
            } else {
                return std::nullopt;
            }
            if (task.end < task.start || tasks.size() >= kMaxTasks) {
                return std::nullopt;
            }
            if (!id.empty()) {
                ids[id] = tasks.size();
            }
            tasks.push_back(std::move(task));
        }
    }
    if (tasks.empty()) {
        return std::nullopt;
    }
    double first = tasks.front().start;
    double last = tasks.front().end;
    for (const Task& task : tasks) {
        first = std::min(first, task.start);
        last = std::max(last, task.end);
    }
    const double span = std::max(1.0, last - first);
    if (span > kMaxSpan) {
        return std::nullopt;
    }

    const Label heading = make_label(title, theme, theme.heading_color, 1.15F, true);
    std::vector<Label> names;
    std::vector<Label> groups;
    float label_width = 80.0F;
    for (const Task& task : tasks) {
        names.push_back(make_label(task.name, theme, theme.text_color, 1.0F, false, true));
        label_width = std::max(label_width, names.back().width);
    }
    for (const std::string& section : sections) {
        groups.push_back(make_label(section, theme, theme.chrome_accent_color, 1.0F, true, true));
        label_width = std::max(label_width, groups.back().width);
    }
    label_width += 16.0F;

    constexpr float kChart = 620.0F;
    constexpr float kRow = 28.0F;
    const float top = heading.empty() ? 0.0F : heading.height + 14.0F;
    // Rows: one per task and one per named section that has tasks.
    float rows = 0.0F;
    for (size_t i = 0; i < tasks.size(); ++i) {
        const bool titled = (i == 0 || tasks[i].section != tasks[i - 1].section) &&
                            !groups[tasks[i].section].empty();
        rows += titled ? 2.0F : 1.0F;
    }
    const float axis = top + (rows * kRow);
    const float width = std::max(label_width + kChart + 30.0F, heading.width);
    const float height = axis + 24.0F;
    const auto x_of = [&](double day) {
        return label_width + static_cast<float>((day - first) / span) * kChart;
    };

    SkPictureRecorder recorder;
    SkCanvas* canvas = recorder.beginRecording(SkRect::MakeWH(width, height));
    heading.draw_centered(canvas, width * 0.5F, heading.height * 0.5F);

    const double step = std::max(1.0, std::ceil(span / 8.0));
    for (double day = first; day <= first + span + 0.01; day += step) {
        const float x = x_of(day);
        canvas->drawLine(x, top, x, axis, stroke_paint(theme.rule_color, 1.0F));
        const Label tick = make_label(day_text(day), theme, theme.quote_color, 0.85F);
        tick.draw_centered(canvas, x, axis + 12.0F);
    }

    float y = top;
    for (size_t i = 0; i < tasks.size(); ++i) {
        const Task& task = tasks[i];
        const Label& group = groups[task.section];
        if ((i == 0 || task.section != tasks[i - 1].section) && !group.empty()) {
            group.draw_centered(canvas, group.width * 0.5F, y + (kRow * 0.5F));
            y += kRow;
        }
        const float middle = y + (kRow * 0.5F);
        names[i].draw_centered(canvas, names[i].width * 0.5F, middle);
        const SkColor base = task.critical ? theme.diff_removed_color
                             : task.done
                                 ? theme.syntax_comment_color
                                 : theme.chart_colors[task.section % theme.chart_colors.size()];
        const float left = x_of(task.start);
        if (task.milestone) {
            SkPathBuilder diamond;
            diamond.moveTo(left, middle - 8.0F)
                .lineTo(left + 8.0F, middle)
                .lineTo(left, middle + 8.0F)
                .lineTo(left - 8.0F, middle)
                .close();
            canvas->drawPath(diamond.detach(), fill_paint(base));
        } else {
            const SkRect bar = SkRect::MakeLTRB(
                left, y + 6.0F, std::max(x_of(task.end), left + 3.0F), y + kRow - 6.0F);
            canvas->drawRoundRect(bar, 4.0F, 4.0F, fill_paint(base));
            if (task.active) {
                canvas->drawRoundRect(bar, 4.0F, 4.0F, stroke_paint(theme.heading_color, 1.5F));
            }
        }
        y += kRow;
    }
    return Diagram{recorder.finishRecordingAsPicture(), width, height};
}

}  // namespace vellum::render::diagram
