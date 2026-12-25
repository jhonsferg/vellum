// SPDX-License-Identifier: MIT
#include "render/live_preview.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace vellum::render {

namespace {

constexpr int kMaxNesting = 8;

bool word(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 ||
           static_cast<unsigned char>(c) >= 0x80;
}

size_t run_of(std::string_view text, size_t at, char c) {
    size_t n = 0;
    while (at + n < text.size() && text[at + n] == c) {
        ++n;
    }
    return n;
}

// Position of the closer of the `open` at `at`, counting nested ones.
size_t matching(std::string_view text, size_t at, char open, char close) {
    int depth = 0;
    for (size_t i = at; i < text.size(); ++i) {
        if (text[i] == '\\') {
            ++i;
        } else if (text[i] == open) {
            ++depth;
        } else if (text[i] == close && --depth == 0) {
            return i;
        }
    }
    return std::string_view::npos;
}

// An URL or e-mail address as written between "<" and ">".
bool is_address(std::string_view text) {
    if (text.empty() || text.find_first_of(" \t<") != std::string_view::npos) {
        return false;
    }
    if (text.starts_with("http://") || text.starts_with("https://") ||
        text.starts_with("mailto:")) {
        return true;
    }
    const size_t at = text.find('@');
    return at != std::string_view::npos && at > 0 && text.find('.', at) != std::string_view::npos &&
           text.find('/') == std::string_view::npos;
}

struct Tag {
    std::string_view name;
    unsigned flags = 0;
};

// The opening tags whose effect the live view can show; an empty name otherwise.
Tag inline_tag(std::string_view inside) {
    constexpr std::pair<std::string_view, unsigned> kTags[] = {
        {"b", kLiveBold},     {"strong", kLiveBold}, {"i", kLiveItalic},  {"em", kLiveItalic},
        {"del", kLiveStrike}, {"s", kLiveStrike},    {"code", kLiveCode}, {"kbd", kLiveCode},
        {"a", kLiveLink},     {"span", 0U},          {"u", 0U},           {"ins", 0U}};
    const std::string_view name = inside.substr(0, inside.find_first_of(" \t"));
    for (const auto& [known, flags] : kTags) {
        if (name == known) {
            return {known, flags};
        }
    }
    return {};
}

// Position of the "</name>" that closes a tag opened before `from`, or npos.
size_t closing_tag(std::string_view line, size_t from, std::string_view name) {
    int depth = 0;
    for (size_t at = line.find('<', from); at != std::string_view::npos;
         at = line.find('<', at + 1)) {
        std::string_view rest = line.substr(at + 1);
        const bool closes = rest.starts_with('/');
        rest.remove_prefix(closes ? 1 : 0);
        if (!rest.starts_with(name) || rest.size() == name.size()) {
            continue;
        }
        const char next = rest[name.size()];
        if (closes && next == '>') {
            if (depth-- == 0) {
                return at;
            }
        } else if (!closes && (next == '>' || next == ' ')) {
            ++depth;
        }
    }
    return std::string_view::npos;
}

// Position of the dollars that close a formula opened with `n` of them at `at`.
// As in the parser: no space inside the dollars, no digit after the closing one.
size_t closing_math(std::string_view line, size_t at, size_t n) {
    if (n > 2 || at + n >= line.size() || line[at + n] == ' ') {
        return std::string_view::npos;
    }
    for (size_t i = at + n; i < line.size(); ++i) {
        if (line[i] == '\\') {
            ++i;
        } else if (line[i] == '$') {
            const size_t found = run_of(line, i, '$');
            if (found == n && i > at + n && line[i - 1] != ' ' &&
                (i + n >= line.size() ||
                 std::isdigit(static_cast<unsigned char>(line[i + n])) == 0)) {
                return i;
            }
            i += found - 1;
        }
    }
    return std::string_view::npos;
}

// The address inside "(url "title")" or "(<url>)".
std::string_view destination(std::string_view inside) {
    const size_t from = inside.find_first_not_of(' ');
    if (from == std::string_view::npos) {
        return {};
    }
    inside.remove_prefix(from);
    if (inside.starts_with('<')) {
        return inside.substr(1, inside.find('>') - 1);
    }
    return inside.substr(0, inside.find(' '));
}

// Walks the text between markers; `line` arrives trimmed at `to`.
class Inline {
   public:
    Inline(std::string_view line, LiveLine& out) : line_(line), out_(out) {}

    void parse(size_t from, size_t to, unsigned flags, int depth) {
        const std::string_view line = line_.substr(0, to);
        size_t plain = from;
        size_t i = from;
        const auto flush = [&](size_t end) { style(plain, end, flags); };
        while (i < to) {
            const char c = line[i];
            if (c == '\\' && i + 1 < to && std::ispunct(static_cast<unsigned char>(line[i + 1]))) {
                flush(i);
                hide(i, 1, true);
                plain = i + 1;
                i += 2;
            } else if (c == '`') {
                const size_t n = run_of(line, i, '`');
                const size_t close = line.find(std::string(n, '`'), i + n);
                if (close == std::string_view::npos) {
                    i += n;
                    continue;
                }
                flush(i);
                hide(i, n, true);
                style(i + n, close, flags | kLiveCode);
                hide(close, n, false);
                i = plain = close + n;
            } else if (c == '!' && i + 1 < to && line[i + 1] == '[') {
                const size_t text = matching(line, i + 1, '[', ']');
                const size_t end =
                    text != std::string_view::npos && text + 1 < to && line[text + 1] == '('
                        ? matching(line, text + 1, '(', ')')
                        : std::string_view::npos;
                const std::string_view source =
                    end == std::string_view::npos
                        ? std::string_view{}
                        : destination(line.substr(text + 2, end - text - 2));
                if (source.empty()) {
                    i = end != std::string_view::npos ? end + 1 : i + 1;
                    continue;
                }
                flush(i);
                object({i, end + 1 - i, source, line.substr(i + 2, text - i - 2)});
                i = plain = end + 1;
            } else if (c == '$') {
                const size_t n = run_of(line, i, '$');
                const size_t close = closing_math(line, i, n);
                if (close == std::string_view::npos) {
                    i += n;
                    continue;
                }
                flush(i);
                object({i, close + n - i, line.substr(i + n, close - i - n), {}, true, n == 2});
                i = plain = close + n;
            } else if (c == '[' && depth < kMaxNesting) {
                const size_t text = matching(line, i, '[', ']');
                size_t end = std::string_view::npos;
                if (text != std::string_view::npos && text + 1 < to) {
                    if (line[text + 1] == '(') {
                        end = matching(line, text + 1, '(', ')');
                    } else if (line[text + 1] == '[') {
                        end = matching(line, text + 1, '[', ']');
                    }
                }
                if (end == std::string_view::npos || text == i + 1) {
                    ++i;
                    continue;
                }
                flush(i);
                hide(i, 1, true);
                parse(i + 1, text, flags | kLiveLink, depth + 1);
                hide(text, end + 1 - text, false);
                i = plain = end + 1;
            } else if (c == '<') {
                const size_t end = line.find('>', i + 1);
                if (end == std::string_view::npos) {
                    ++i;
                    continue;
                }
                const std::string_view inside = line.substr(i + 1, end - i - 1);
                if (is_address(inside)) {
                    flush(i);
                    hide(i, 1, true);
                    style(i + 1, end, flags | kLiveLink);
                    hide(end, 1, false);
                    i = plain = end + 1;
                    continue;
                }
                const Tag tag = inline_tag(inside);
                const size_t close = tag.name.empty() || depth >= kMaxNesting
                                         ? std::string_view::npos
                                         : closing_tag(line, end + 1, tag.name);
                if (close == std::string_view::npos) {
                    i = end + 1;
                    continue;
                }
                flush(i);
                hide(i, end + 1 - i, true);
                parse(end + 1, close, flags | tag.flags, depth + 1);
                const size_t after = close + tag.name.size() + 3;  // "</name>"
                hide(close, after - close, false);
                i = plain = after;
            } else if (c == 'h' && (line.substr(i).starts_with("http://") ||
                                    line.substr(i).starts_with("https://"))) {
                const size_t end = std::min(line.find_first_of(" \t<>)", i), to);
                flush(i);
                style(i, end, flags | kLiveLink);
                i = plain = end;
            } else if (c == '*' || c == '_' || c == '~') {
                const size_t n = run_of(line, i, c);
                const size_t close =
                    depth < kMaxNesting ? closing(line, i, n) : std::string_view::npos;
                if (close == std::string_view::npos) {
                    i += n;
                    continue;
                }
                const unsigned extra = c == '~' ? kLiveStrike
                                       : n == 1 ? kLiveItalic
                                       : n == 2 ? kLiveBold
                                                : kLiveBold | kLiveItalic;
                flush(i);
                hide(i, n, true);
                parse(i + n, close, flags | extra, depth + 1);
                hide(close, n, false);
                i = plain = close + n;
            } else {
                ++i;
            }
        }
        flush(to);
    }

    void style(size_t from, size_t to, unsigned flags) {
        if (to > from && flags != 0) {
            out_.styles.push_back({from, to - from, flags});
        }
    }

    void hide(size_t from, size_t length, bool opening, std::string_view instead = {}) {
        out_.marks.push_back({from, length, opening, instead});
    }

    void object(const LiveObject& found) {
        hide(found.offset, found.length, true, kLiveObjectMark);
        out_.objects.push_back(found);
    }

   private:
    // Where the emphasis of `n` signs starting at `at` closes, or npos.
    static size_t closing(std::string_view line, size_t at, size_t n) {
        const char c = line[at];
        const bool bad_length = c == '~' ? n != 2 : n > 3;
        if (bad_length || at + n >= line.size() || line[at + n] == ' ' ||
            (c == '_' && at > 0 && word(line[at - 1]))) {
            return std::string_view::npos;
        }
        for (size_t i = at + n + 1; i < line.size();) {
            if (line[i] == '\\') {
                i += 2;
            } else if (line[i] == '`') {
                const size_t ticks = run_of(line, i, '`');
                const size_t end = line.find(std::string(ticks, '`'), i + ticks);
                i = end == std::string_view::npos ? i + ticks : end + ticks;
            } else if (line[i] == c) {
                const size_t found = run_of(line, i, c);
                const bool inside = c == '_' && i + found < line.size() && word(line[i + found]);
                if (found == n && line[i - 1] != ' ' && !inside) {
                    return i;
                }
                i += found;
            } else {
                ++i;
            }
        }
        return std::string_view::npos;
    }

    std::string_view line_;
    LiveLine& out_;
};

bool is_rule(std::string_view line) {
    const size_t at = line.find_first_not_of(' ');
    if (at == std::string_view::npos || at > 3 ||
        std::string_view("-*_").find(line[at]) == std::string_view::npos) {
        return false;
    }
    const std::string only{line[at], ' '};
    return line.find_first_not_of(only) == std::string_view::npos &&
           std::ranges::count(line, line[at]) >= 3;
}

std::string_view trimmed(std::string_view line) {
    const size_t from = line.find_first_not_of(" \t");
    if (from == std::string_view::npos) {
        return {};
    }
    return line.substr(from, line.find_last_not_of(" \t") + 1 - from);
}

// The |---|:--:| row that turns what is above it into a table.
bool is_delimiter_row(std::string_view line) {
    const std::string_view row = trimmed(line);
    return !row.empty() && row.find_first_not_of("|-: \t") == std::string_view::npos &&
           row.find('-') != std::string_view::npos && row.find('|') != std::string_view::npos;
}

// ![text](path) and nothing else on the line.
bool is_image(std::string_view line) {
    const std::string_view text = trimmed(line);
    if (!text.starts_with("![")) {
        return false;
    }
    const size_t close = matching(text, 1, '[', ']');
    return close != std::string_view::npos && close + 1 < text.size() && text[close + 1] == '(' &&
           matching(text, close + 1, '(', ')') == text.size() - 1;
}

}  // namespace

int heading_level(std::string_view line, const MarkdownState& state) {
    if (state.fence != '\0' || state.comment || state.front_matter) {
        return 0;
    }
    const size_t at = line.find_first_not_of(' ');
    if (at == std::string_view::npos || at > 3 || line[at] != '#') {
        return 0;
    }
    const size_t end = std::min(line.find_first_not_of('#', at), line.size());
    const size_t level = end - at;
    return level <= 6 && (end == line.size() || line[end] == ' ') ? static_cast<int>(level) : 0;
}

LiveLine live_line(std::string_view line, const MarkdownState& state, bool first_line,
                   bool after_blank) {
    LiveLine out;
    if (state.comment || state.front_matter || (first_line && line == "---")) {
        return out;
    }
    const MarkdownState following = advance_markdown(line, state, first_line);
    int depth = 0;
    const size_t skip = quote_prefix(line, state.fence != '\0' ? state.quote : 8, depth);
    const bool inside = state.fence != '\0' && depth == state.quote;
    if (inside || following.fence != '\0') {
        out.code = true;
        out.quote = depth;
        out.fence = !inside || following.fence == '\0';
        if (out.fence) {
            if (!inside) {
                const std::string_view body = trimmed(line.substr(skip));
                out.language = trimmed(
                    body.substr(std::min(body.find_first_not_of(body.front()), body.size())));
            }
            out.marks.push_back({0, line.size(), true, {}});
        } else if (skip > 0) {
            out.marks.push_back({0, skip, true, {}});
        }
        return out;
    }
    // Comments and tables are left as they are.
    const std::string_view bare = trimmed(line);
    if (bare.starts_with("<!--") || bare.starts_with("|")) {
        return out;
    }
    Inline text(line, out);
    size_t at = 0;
    unsigned base = 0;
    // Quotes: each "> " disappears and a bar is drawn instead.
    for (;;) {
        const size_t next = line.find_first_not_of(' ', at);
        if (next == std::string_view::npos || next - at > 3 || line[next] != '>') {
            break;
        }
        const size_t end = next + 1 < line.size() && line[next + 1] == ' ' ? next + 2 : next + 1;
        text.hide(at, end - at, true);
        at = end;
        ++out.quote;
        base = kLiveQuote;
    }
    if ((after_blank || out.quote > 0) && is_rule(line.substr(at))) {
        out.rule = true;
        text.hide(at, line.size() - at, true);
        return out;
    }
    if (out.quote == 0) {
        if (const int level = heading_level(line, state); level > 0) {
            out.heading = level;
            const size_t hash = line.find('#');
            const size_t rest = line.find_first_not_of(' ', hash + static_cast<size_t>(level));
            // Without text behind it, the line would disappear.
            if (rest != std::string_view::npos) {
                text.hide(hash, rest - hash, true);
                text.parse(rest, line.size(), kLiveHeading, 0);
            }
            return out;
        }
    }
    // Bullets and task boxes.
    const size_t item = line.find_first_not_of(" \t", at);
    if (item != std::string_view::npos && item + 1 < line.size() &&
        std::string_view("-*+").find(line[item]) != std::string_view::npos &&
        line[item + 1] == ' ') {
        const std::string_view rest = line.substr(item + 2);
        const bool task = rest.size() >= 3 && rest[0] == '[' && rest[2] == ']' &&
                          (rest[1] == ' ' || rest[1] == 'x' || rest[1] == 'X') &&
                          (rest.size() == 3 || rest[3] == ' ');
        const size_t length = task ? 5 : 1;
        // The editor draws the box on top: the character only makes room.
        const std::string_view glyph = task ? "\u2610" : "\u2022";
        text.hide(item, length, true, glyph);
        text.style(item, item + length, base | (task ? kLiveBox : kLiveMarker));
        if (task) {
            out.box = item + 3;
            out.done = rest[1] != ' ';
        }
        at = item + length;
    }
    text.parse(at, line.size(), base, 0);
    return out;
}

size_t hanging_prefix(std::string_view line) {
    int depth = 0;
    const size_t quoted = quote_prefix(line, 8, depth);
    size_t at = std::min(line.find_first_not_of(' ', quoted), line.size());
    size_t marker = at;
    while (marker < line.size() && marker - at < 9 &&
           std::isdigit(static_cast<unsigned char>(line[marker])) != 0) {
        ++marker;
    }
    const std::string_view bullets = marker > at ? ".)" : "-*+";
    if (marker + 1 >= line.size() || bullets.find(line[marker]) == std::string_view::npos ||
        line[marker + 1] != ' ') {
        return quoted;
    }
    at = marker + 2;
    if (at + 3 < line.size() && line[at] == '[' && line[at + 2] == ']' && line[at + 3] == ' ') {
        at += 4;
    }
    return at;
}

std::string shown_text(std::string_view line, const std::vector<HiddenMark>& marks) {
    std::string out;
    size_t done = 0;
    for (const HiddenMark& mark : marks) {
        out += line.substr(done, mark.start - done);
        out += mark.instead;
        done = mark.start + mark.length;
    }
    out += line.substr(done);
    return out;
}

size_t to_shown(size_t offset, const std::vector<HiddenMark>& marks) {
    size_t removed = 0;
    size_t added = 0;
    for (const HiddenMark& mark : marks) {
        if (offset <= mark.start) {
            break;
        }
        if (offset < mark.start + mark.length) {  // inside the marker
            return mark.start - removed + added +
                   std::min(offset - mark.start, mark.instead.size());
        }
        removed += mark.length;
        added += mark.instead.size();
    }
    return offset - removed + added;
}

size_t to_source(size_t shown, const std::vector<HiddenMark>& marks) {
    size_t removed = 0;
    size_t added = 0;
    for (const HiddenMark& mark : marks) {
        const size_t at = mark.start - removed + added;  // where it falls in what is shown
        if (shown < at) {
            break;
        }
        if (!mark.instead.empty()) {
            if (shown < at + mark.instead.size()) {
                return mark.start;
            }
        } else if (shown == at && !mark.opening) {
            break;
        }
        removed += mark.length;
        added += mark.instead.size();
    }
    return shown + removed - added;
}

std::string block_source(std::string_view source, const LineBlock& block) {
    std::string out;
    for (size_t at = 0; at <= source.size();) {
        const size_t end = std::min(source.find('\n', at), source.size());
        const std::string_view line = source.substr(at, end - at);
        int depth = 0;
        const size_t skip = quote_prefix(line, 8, depth);
        size_t blank = 0;
        while (blank < block.indent && skip + blank < line.size() && line[skip + blank] == ' ') {
            ++blank;
        }
        out += line.substr(0, skip);
        out += line.substr(skip + blank);
        if (end == source.size()) {
            break;
        }
        out += '\n';
        at = end + 1;
    }
    return out;
}

std::vector<LineBlock> find_line_blocks(const std::vector<std::string_view>& lines) {
    std::vector<LineBlock> blocks;
    MarkdownState state;
    // What a line holds once its quote marks are taken off.
    const auto body_of = [&](size_t i, int& depth) {
        return lines[i].substr(quote_prefix(lines[i], 8, depth));
    };
    for (size_t i = 0; i < lines.size();) {
        int depth = 0;
        const std::string_view body = body_of(i, depth);
        const std::string_view line = trimmed(body);
        const size_t indent = std::min(body.find_first_not_of(' '), body.size());
        const bool indented = indent >= state.list + 4;  // code
        const bool outside = state.fence == '\0' && !state.comment && !state.front_matter &&
                             !(i == 0 && lines[i] == "---");
        size_t end = i;  // last line of the block
        bool found = false;
        // The next line, if it belongs to the same quote.
        const auto row = [&](size_t j) {
            int other = 0;
            const std::string_view text = j < lines.size() ? body_of(j, other) : std::string_view{};
            return other == depth ? text : std::string_view{};
        };
        if (outside && !indented) {
            if (line.starts_with("```") || line.starts_with("~~~")) {
                const size_t n = run_of(line, 0, line[0]);
                std::string_view language = trimmed(line.substr(n));
                language = language.substr(0, language.find_first_of(" \t{"));
                const bool diagram = language == "mermaid" || language == "plantuml" ||
                                     language == "puml" || language == "dot" ||
                                     language == "graphviz" || language == "math";
                MarkdownState inside = advance_markdown(lines[i], state, false);
                for (size_t j = i + 1; diagram && j < lines.size() && inside.fence != '\0'; ++j) {
                    inside = advance_markdown(lines[j], inside, false);
                    if (inside.fence == '\0') {
                        end = j;
                        found = true;
                    }
                }
            } else if (line.starts_with("$$")) {
                if (line.size() > 3 && line.ends_with("$$")) {
                    found = true;
                } else if (line == "$$") {
                    for (size_t j = i + 1; !trimmed(row(j)).empty(); ++j) {
                        if (trimmed(row(j)).ends_with("$$")) {
                            end = j;
                            found = true;
                            break;
                        }
                    }
                }
            } else if (is_image(line)) {
                found = true;
            } else if (line.find('|') != std::string_view::npos && is_delimiter_row(row(i + 1))) {
                end = i + 1;
                while (row(end + 1).find('|') != std::string_view::npos) {
                    ++end;
                }
                found = true;
            }
        }
        if (found) {
            blocks.push_back({i, end, state.list > 0 ? indent : 0});
        }
        for (; i <= end; ++i) {
            state = advance_markdown(lines[i], std::move(state), i == 0);
        }
    }
    return blocks;
}

}  // namespace vellum::render
