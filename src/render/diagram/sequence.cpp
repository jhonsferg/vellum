// SPDX-License-Identifier: MIT
// Sequence diagrams (Mermaid and PlantUML).
#include <algorithm>
#include <map>
#include <regex>

#include "include/core/SkPictureRecorder.h"
#include "render/diagram/common.h"

namespace vellum::render::diagram {

namespace {

constexpr size_t kMaxParticipants = 30;

struct Participant {
    std::string text;
    bool actor = false;
};

struct Event {
    enum class Kind { Message, Note, Open, Else, Close, Divider };
    Kind kind = Kind::Message;
    int from = 0;
    int to = 0;
    std::string text;
    std::string tag;  // "loop", "alt"...
    bool dashed = false;
    bool open_head = false;
    bool cross = false;
    int side = 0;  // note: -1 left, 0 over, 1 right
};

struct Script {
    std::vector<Participant> participants;
    std::map<std::string, int, std::less<>> ids;
    std::vector<Event> events;
    std::string title;
    bool numbered = false;

    int participant(const std::string& raw) {
        std::string id = trim(raw);
        if (id.size() >= 2 && id.front() == '"' && id.back() == '"') {
            id = id.substr(1, id.size() - 2);
        }
        const auto [at, added] = ids.try_emplace(id, static_cast<int>(participants.size()));
        if (added) {
            participants.push_back({clean_label(id), false});
        }
        return at->second;
    }
};

// participant/actor X [as Y]. In Mermaid "X as Text"; in PlantUML the text is
// quoted on either side.
bool read_participant(const std::string& line, Script& script, bool plantuml) {
    static const std::regex declaration(
        R"re(^(participant|actor|database|boundary|control|entity|collections|queue)\s+("[^"]*"|[^\s"]+)(?:\s+as\s+("[^"]*"|.+?))?(?:\s+#\w+)?$)re");
    std::smatch match;
    if (!std::regex_match(line, match, declaration)) {
        return false;
    }
    std::string id = match[2];
    std::string text = match[3].matched ? match[3].str() : id;
    if (plantuml && match[3].matched && !text.empty() && text.front() != '"') {
        std::swap(id, text);  // "Long name" as N
    }
    const int index = script.participant(id);
    script.participants[static_cast<size_t>(index)] = {clean_label(text), match[1] == "actor"};
    return true;
}

bool read_message(const std::string& line, Script& script, bool plantuml) {
    static const std::regex mermaid(
        R"(^(.+?)\s*(-->>|->>|--x|-x|--\)|-\)|-->|->)\s*[+-]?\s*([^:]+?)\s*:\s*(.*)$)");
    static const std::regex uml(
        R"re(^("[^"]*"|[\w.]+)\s*(<<--|<<-|<--|<-|-->>|->>|-->|->)\s*("[^"]*"|[\w.]+)\s*(?::\s*(.*))?$)re");
    std::smatch match;
    if (!std::regex_match(line, match, plantuml ? uml : mermaid)) {
        return false;
    }
    const std::string arrow = match[2];
    std::string from = match[1];
    std::string to = match[3];
    if (arrow.front() == '<') {
        std::swap(from, to);
    }
    Event event;
    event.from = script.participant(from);
    event.to = script.participant(to);
    event.text = clean_label(match[4].str());
    event.dashed = arrow.find("--") != std::string::npos;
    event.cross = arrow.back() == 'x';
    // Mermaid: "->" without a filled head; PlantUML: "->>" and "<<-" open head.
    event.open_head =
        plantuml ? arrow.find(">>") != std::string::npos || arrow.find("<<") != std::string::npos
                 : arrow.back() == ')' || arrow == "->" || arrow == "-->";
    script.events.push_back(std::move(event));
    return true;
}

bool read_note(const std::vector<std::string>& lines, size_t& i, Script& script) {
    static const std::regex note(
        R"(^[Nn]ote\s+(left of|right of|over|left|right)\s*([^:]*?)\s*(?::\s*(.*))?$)");
    std::smatch match;
    if (!std::regex_match(lines[i], match, note)) {
        return false;
    }
    Event event;
    event.kind = Event::Kind::Note;
    const std::string where = match[1];
    event.side = where.starts_with("left") ? -1 : where.starts_with("right") ? 1 : 0;
    const std::string targets = match[2];
    if (targets.empty()) {
        if (script.events.empty()) {
            return false;
        }
        event.from = event.to = script.events.back().to;
    } else {
        const size_t comma = targets.find(',');
        event.from = script.participant(targets.substr(0, comma));
        event.to =
            comma == std::string::npos ? event.from : script.participant(targets.substr(comma + 1));
    }
    if (match[3].matched) {
        event.text = clean_label(match[3].str());
    } else {
        // Multi-line note (PlantUML).
        for (++i; i < lines.size() && lines[i] != "end note"; ++i) {
            event.text += (event.text.empty() ? "" : "\n") + lines[i];
        }
        if (i == lines.size()) {
            return false;
        }
    }
    script.events.push_back(std::move(event));
    return true;
}

std::optional<Script> parse(const std::vector<std::string>& lines, bool plantuml) {
    static const std::regex block(R"(^(loop|alt|opt|par|critical|break|rect|group)(?:\s+(.*))?$)");
    static const std::regex branch(R"(^(else|and|option)(?:\s+(.*))?$)");
    Script script;
    int depth = 0;
    for (size_t i = plantuml ? 0 : 1; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        std::smatch match;
        const std::string word = line.substr(0, line.find(' '));
        if (word == "@startuml" || word == "@enduml" || word == "activate" ||
            word == "deactivate" || (plantuml && (word == "skinparam" || word == "hide"))) {
            continue;
        }
        if (line == "autonumber") {
            script.numbered = true;
        } else if (word == "title") {
            script.title = clean_label(std::string_view(line).substr(5));
        } else if (read_participant(line, script, plantuml) || read_note(lines, i, script)) {
            continue;
        } else if (std::regex_match(line, match, block)) {
            Event event;
            event.kind = Event::Kind::Open;
            event.tag = match[1] == "rect" ? "" : match[1].str();
            event.text = match[1] == "rect" ? "" : clean_label(match[2].str());
            script.events.push_back(std::move(event));
            ++depth;
        } else if (std::regex_match(line, match, branch) && depth > 0) {
            Event event;
            event.kind = Event::Kind::Else;
            event.text = clean_label(match[2].str());
            script.events.push_back(std::move(event));
        } else if (line == "end" && depth > 0) {
            Event event;
            event.kind = Event::Kind::Close;
            script.events.push_back(std::move(event));
            --depth;
        } else if (plantuml && line.size() > 4 && line.starts_with("==") && line.ends_with("==")) {
            Event event;
            event.kind = Event::Kind::Divider;
            event.text = trim(std::string_view(line).substr(2, line.size() - 4));
            script.events.push_back(std::move(event));
        } else if (!read_message(line, script, plantuml)) {
            return std::nullopt;
        }
        if (script.participants.size() > kMaxParticipants || script.events.size() > kMaxEdges) {
            return std::nullopt;
        }
    }
    if (depth != 0 || script.participants.empty()) {
        return std::nullopt;
    }
    return script;
}

}  // namespace

std::optional<Diagram> sequence(const std::vector<std::string>& lines, const Theme& theme,
                                bool plantuml) {
    std::optional<Script> parsed = parse(lines, plantuml);
    if (!parsed) {
        return std::nullopt;
    }
    Script& script = *parsed;
    const size_t count = script.participants.size();

    std::vector<Label> names;
    std::vector<float> box_width;
    float head = 36.0F;
    for (const Participant& p : script.participants) {
        names.push_back(make_label(p.text, theme, theme.heading_color, 1.0F, true));
        box_width.push_back(std::max(names.back().width + 28.0F, 80.0F));
        head = std::max(head, names.back().height + (p.actor ? 42.0F : 18.0F));
    }
    std::vector<Label> texts;
    int number = 0;
    for (const Event& event : script.events) {
        std::string text = event.text;
        if (script.numbered && event.kind == Event::Kind::Message) {
            text = std::to_string(++number) + ". " + text;
        }
        texts.push_back(make_label(text, theme, theme.text_color, 0.95F));
    }

    // Minimum distance between lifelines.
    std::vector<float> x(count, 0.0F);
    for (size_t j = 0; j < count; ++j) {
        float at = j == 0 ? box_width[0] * 0.5F
                          : x[j - 1] + ((box_width[j - 1] + box_width[j]) * 0.5F) + 28.0F;
        for (size_t e = 0; e < script.events.size(); ++e) {
            const Event& event = script.events[e];
            const auto low = static_cast<size_t>(std::min(event.from, event.to));
            const auto high = static_cast<size_t>(std::max(event.from, event.to));
            const float need = texts[e].width + 36.0F;
            if (event.kind == Event::Kind::Message && high == j && low < j) {
                at = std::max(at, x[low] + need);
            } else if (event.kind == Event::Kind::Message && low == high && low + 1 == j) {
                at = std::max(at, x[low] + need + 30.0F);
            } else if (event.kind == Event::Kind::Note && event.side == 1 && high + 1 == j) {
                at = std::max(at, x[high] + need);
            } else if (event.kind == Event::Kind::Note && event.side == -1 && low == j && j > 0) {
                at = std::max(at, x[j - 1] + need);
            }
        }
        x[j] = at;
    }

    // Height of each event and horizontal extent.
    const Label title = make_label(script.title, theme, theme.heading_color, 1.15F, true);
    const float top = title.empty() ? 0.0F : title.height + 14.0F;
    float left = 0.0F;
    float right = x.back() + (box_width.back() * 0.5F);
    int depth = 0;
    int deepest = 0;
    std::vector<float> ys;
    float y = top + head + 18.0F;
    for (size_t e = 0; e < script.events.size(); ++e) {
        const Event& event = script.events[e];
        const Label& text = texts[e];
        const float a = x[static_cast<size_t>(std::min(event.from, event.to))];
        const float b = x[static_cast<size_t>(std::max(event.from, event.to))];
        ys.push_back(y);
        switch (event.kind) {
            case Event::Kind::Message:
                y += text.height + 20.0F + (event.from == event.to ? 18.0F : 0.0F);
                if (event.from == event.to) {
                    right = std::max(right, a + 46.0F + text.width);
                }
                break;
            case Event::Kind::Note: {
                y += text.height + 26.0F;
                const float w = text.width + 20.0F;
                if (event.side < 0) {
                    left = std::min(left, a - 8.0F - w);
                } else if (event.side > 0) {
                    right = std::max(right, b + 8.0F + w);
                } else {
                    left = std::min(left, ((a + b) - std::max(w, b - a + 30.0F)) * 0.5F);
                    right = std::max(right, ((a + b) + std::max(w, b - a + 30.0F)) * 0.5F);
                }
                break;
            }
            case Event::Kind::Open:
                deepest = std::max(deepest, ++depth);
                y += 30.0F;
                break;
            case Event::Kind::Else:
                y += 26.0F;
                break;
            case Event::Kind::Close:
                --depth;
                y += 14.0F;
                break;
            case Event::Kind::Divider:
                y += 30.0F;
                break;
        }
    }
    const float bottom = y + 6.0F;
    const float inset = 8.0F * static_cast<float>(deepest);
    left -= inset + 2.0F;
    right = std::max(right + inset + 2.0F, left + title.width);
    const float width = right - left;
    const float height = bottom + head + 2.0F;

    SkPictureRecorder recorder;
    SkCanvas* canvas = recorder.beginRecording(SkRect::MakeWH(width, height));
    canvas->translate(-left, 0.0F);
    title.draw_centered(canvas, (left + right) * 0.5F, title.height * 0.5F);
    for (size_t i = 0; i < count; ++i) {
        canvas->drawLine(x[i], top + head, x[i], bottom,
                         stroke_paint(theme.diagram_border_color, 1.0F, true));
        for (const float at : {top, bottom}) {
            if (script.participants[i].actor) {
                const SkPaint pen = stroke_paint(theme.diagram_line_color);
                canvas->drawCircle(x[i], at + 7.0F, 5.0F, pen);
                canvas->drawLine(x[i], at + 12.0F, x[i], at + 22.0F, pen);
                canvas->drawLine(x[i] - 8.0F, at + 15.0F, x[i] + 8.0F, at + 15.0F, pen);
                canvas->drawLine(x[i], at + 22.0F, x[i] - 6.0F, at + 29.0F, pen);
                canvas->drawLine(x[i], at + 22.0F, x[i] + 6.0F, at + 29.0F, pen);
                names[i].draw_centered(canvas, x[i], at + 30.0F + (names[i].height * 0.5F));
            } else {
                const SkRect box =
                    SkRect::MakeXYWH(x[i] - (box_width[i] * 0.5F), at, box_width[i], head);
                canvas->drawRoundRect(box, 6.0F, 6.0F, fill_paint(theme.diagram_node_color));
                canvas->drawRoundRect(box, 6.0F, 6.0F, stroke_paint(theme.diagram_border_color));
                names[i].draw_centered(canvas, x[i], box.centerY());
            }
        }
    }

    struct Frame {
        size_t event;
        float inset;
    };
    std::vector<Frame> frames;
    for (size_t e = 0; e < script.events.size(); ++e) {
        const Event& event = script.events[e];
        const Label& text = texts[e];
        const float at = ys[e];
        const float from = x[static_cast<size_t>(event.from)];
        const float to = x[static_cast<size_t>(event.to)];
        const float edge = 8.0F * static_cast<float>(deepest - static_cast<int>(frames.size()));
        if (event.kind == Event::Kind::Message) {
            const SkPaint pen = stroke_paint(theme.diagram_line_color, 1.4F, event.dashed);
            float line = at + text.height + 6.0F;
            SkPoint tail{from, line};
            SkPoint tip{to, line};
            if (event.from == event.to) {
                text.draw_centered(canvas, from + 40.0F + (text.width * 0.5F), line + 4.0F);
                canvas->drawLine(from, line - 6.0F, from + 32.0F, line - 6.0F, pen);
                canvas->drawLine(from + 32.0F, line - 6.0F, from + 32.0F, line + 14.0F, pen);
                canvas->drawLine(from + 32.0F, line + 14.0F, from, line + 14.0F, pen);
                tail = {from + 32.0F, line + 14.0F};
                tip = {from, line + 14.0F};
            } else {
                text.draw_centered(canvas, (from + to) * 0.5F, at + (text.height * 0.5F));
                canvas->drawLine(tail.x(), tail.y(), tip.x(), tip.y(), pen);
            }
            if (event.cross) {
                const float cx = tip.x() + (tip.x() > tail.x() ? -6.0F : 6.0F);
                const SkPaint mark = stroke_paint(theme.diagram_line_color, 1.8F);
                canvas->drawLine(cx - 4.0F, tip.y() - 4.0F, cx + 4.0F, tip.y() + 4.0F, mark);
                canvas->drawLine(cx - 4.0F, tip.y() + 4.0F, cx + 4.0F, tip.y() - 4.0F, mark);
            } else {
                arrow_head(canvas, tail, tip, theme.diagram_line_color, !event.open_head);
            }
        } else if (event.kind == Event::Kind::Note) {
            float w = text.width + 20.0F;
            float start = 0.0F;
            if (event.side < 0) {
                start = std::min(from, to) - 8.0F - w;
            } else if (event.side > 0) {
                start = std::max(from, to) + 8.0F;
            } else {
                w = std::max(w, std::abs(to - from) + 30.0F);
                start = ((from + to) - w) * 0.5F;
            }
            const SkRect box = SkRect::MakeXYWH(start, at, w, text.height + 14.0F);
            canvas->drawRoundRect(box, 4.0F, 4.0F, fill_paint(theme.diagram_note_color));
            text.draw_centered(canvas, box.centerX(), box.centerY());
        } else if (event.kind == Event::Kind::Open) {
            frames.push_back({e, edge});
        } else if (event.kind == Event::Kind::Else && !frames.empty()) {
            const float margin = frames.back().inset;
            canvas->drawLine(left + margin, at + 4.0F, right - margin, at + 4.0F,
                             stroke_paint(theme.diagram_border_color, 1.0F, true));
            text.draw_centered(canvas, (left + right) * 0.5F, at + 15.0F);
        } else if (event.kind == Event::Kind::Close && !frames.empty()) {
            const Frame frame = frames.back();
            frames.pop_back();
            const SkRect box = SkRect::MakeLTRB(left + frame.inset, ys[frame.event] + 2.0F,
                                                right - frame.inset, at + 4.0F);
            canvas->drawRoundRect(box, 4.0F, 4.0F, stroke_paint(theme.diagram_border_color, 1.0F));
            const Event& open = script.events[frame.event];
            const Label tag = make_label(open.tag, theme, theme.chrome_accent_color, 0.85F, true);
            tag.draw_centered(canvas, box.left() + 8.0F + (tag.width * 0.5F), box.top() + 11.0F);
            const Label& caption = texts[frame.event];
            caption.draw_centered(canvas, box.left() + 18.0F + tag.width + (caption.width * 0.5F),
                                  box.top() + 11.0F);
        } else if (event.kind == Event::Kind::Divider) {
            canvas->drawLine(left, at + 15.0F, right, at + 15.0F,
                             stroke_paint(theme.diagram_border_color, 1.0F));
            const SkRect back = SkRect::MakeXYWH(((left + right - text.width) * 0.5F) - 8.0F,
                                                 at + 4.0F, text.width + 16.0F, 22.0F);
            canvas->drawRoundRect(back, 4.0F, 4.0F, fill_paint(theme.diagram_node_color));
            text.draw_centered(canvas, back.centerX(), back.centerY());
        }
    }
    return Diagram{recorder.finishRecordingAsPicture(), width, height};
}

}  // namespace vellum::render::diagram
