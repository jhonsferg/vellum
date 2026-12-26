// SPDX-License-Identifier: MIT
#include "render/live_preview.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <optional>
#include <utility>

#include "render/html.h"

namespace vellum::render {

namespace {

constexpr int kMaxNesting = 8;
// A longer paragraph is read line by line: the search for closers is quadratic.
constexpr size_t kMaxJoined = 16 * 1024;

bool space(char c) { return c == ' ' || c == '\t' || c == '\n'; }

// Labels compare without case and with runs of blanks as one space.
std::string normalised(std::string_view label) {
    std::string out;
    bool gap = false;
    for (const char c : label) {
        if (space(c)) {
            gap = !out.empty();
            continue;
        }
        if (gap) {
            out += ' ';
            gap = false;
        }
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// The number at the start of an attribute such as width="120"; 0 for "50%".
float pixels(std::string_view value) {
    int out = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), out);
    const bool percent = end != value.data() + value.size() && *end == '%';
    return error == std::errc{} && !percent && out > 0 ? static_cast<float>(out) : 0.0F;
}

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
    if (text.empty() || text.find_first_of(" \t\n<") != std::string_view::npos) {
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
    const std::string_view name = inside.substr(0, inside.find_first_of(" \t\n"));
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
        } else if (!closes && (next == '>' || space(next))) {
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
    const size_t from = inside.find_first_not_of(" \t\n");
    if (from == std::string_view::npos) {
        return {};
    }
    inside.remove_prefix(from);
    if (inside.starts_with('<')) {
        return inside.substr(1, inside.find('>') - 1);
    }
    return inside.substr(0, inside.find_first_of(" \n"));
}

// Walks the text between markers; `line` arrives trimmed at `to`.
class Inline {
   public:
    Inline(std::string_view line, InlineSpans& out, const LinkDefinitions* links)
        : line_(line), out_(out), links_(links) {}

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
                if (text == std::string_view::npos) {
                    ++i;
                    continue;
                }
                const std::string_view alt = line.substr(i + 2, text - i - 2);
                size_t end = std::string_view::npos;
                std::string_view source;
                if (text + 1 < to && line[text + 1] == '(') {
                    end = matching(line, text + 1, '(', ')');
                    if (end != std::string_view::npos) {
                        source = destination(line.substr(text + 2, end - text - 2));
                    }
                } else if (text + 1 < to && line[text + 1] == '[') {
                    end = matching(line, text + 1, '[', ']');
                    if (end != std::string_view::npos) {
                        const std::string_view label = line.substr(text + 2, end - text - 2);
                        source = defined(label.empty() ? alt : label);
                    }
                } else {
                    end = text;
                    source = defined(alt);
                }
                if (source.empty()) {
                    i = end != std::string_view::npos ? end + 1 : i + 1;
                    continue;
                }
                flush(i);
                object({i, end + 1 - i, std::string(source), std::string(alt)});
                i = plain = end + 1;
            } else if (c == '$') {
                const size_t n = run_of(line, i, '$');
                const size_t close = closing_math(line, i, n);
                if (close == std::string_view::npos) {
                    i += n;
                    continue;
                }
                flush(i);
                object({i,
                        close + n - i,
                        std::string(line.substr(i + n, close - i - n)),
                        {},
                        true,
                        n == 2});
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
                // "[label]" alone is a link if the document defines the label.
                // A definition line keeps its brackets.
                const bool definition = text != std::string_view::npos && text + 1 < to &&
                                        line[text + 1] == ':' && line.find_first_not_of(" >") == i;
                if (end == std::string_view::npos && text != std::string_view::npos &&
                    !definition && !defined(line.substr(i + 1, text - i - 1)).empty()) {
                    end = text;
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
                if (inside.starts_with("img") && inside.size() > 3 &&
                    (space(inside[3]) || inside[3] == '/')) {
                    if (auto image = image_tag(i, end)) {
                        flush(i);
                        object(*image);
                        i = plain = end + 1;
                    } else {
                        i = end + 1;
                    }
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
                const size_t end = std::min(line.find_first_of(" \t\n<>)", i), to);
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
        if (bad_length || at + n >= line.size() || space(line[at + n]) ||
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
                if (found == n && !space(line[i - 1]) && !inside) {
                    return i;
                }
                i += found;
            } else {
                ++i;
            }
        }
        return std::string_view::npos;
    }

    // The address a label stands for, or empty.
    [[nodiscard]] std::string_view defined(std::string_view label) const {
        if (links_ == nullptr || label.empty() || label.starts_with('^')) {
            return {};
        }
        const auto found = links_->find(normalised(label));
        return found == links_->end() ? std::string_view{} : std::string_view(found->second);
    }

    // The image of the <img> tag between `from` and `end`, if it has a source.
    [[nodiscard]] std::optional<LiveObject> image_tag(size_t from, size_t end) const {
        for (const html::Token& token : html::tokenize(line_.substr(from, end + 1 - from))) {
            if (token.kind == html::Token::Kind::Open && !token.attribute("src").empty()) {
                LiveObject out{from, end + 1 - from, token.attribute("src"),
                               token.attribute("alt")};
                out.width = pixels(token.attribute("width"));
                out.height = pixels(token.attribute("height"));
                return out;
            }
        }
        return std::nullopt;
    }

    std::string_view line_;
    InlineSpans& out_;
    const LinkDefinitions* links_;
};

// The quote marks, bullet and task box a line starts with: where its text begins.
struct Prefix {
    size_t text = 0;  ///< First byte after them.
    int quote = 0;    ///< Quote depth.
    size_t quote_end = 0;
    size_t bullet = std::string_view::npos;
    bool task = false;
};

Prefix prefix_of(std::string_view line) {
    Prefix out;
    for (;;) {
        const size_t next = line.find_first_not_of(' ', out.text);
        if (next == std::string_view::npos || next - out.text > 3 || line[next] != '>') {
            break;
        }
        out.text = next + 1 < line.size() && line[next + 1] == ' ' ? next + 2 : next + 1;
        ++out.quote;
    }
    out.quote_end = out.text;
    const size_t item = line.find_first_not_of(" \t", out.text);
    if (item != std::string_view::npos && item + 1 < line.size() &&
        std::string_view("-*+").find(line[item]) != std::string_view::npos &&
        line[item + 1] == ' ') {
        const std::string_view rest = line.substr(item + 2);
        out.task = rest.size() >= 3 && rest[0] == '[' && rest[2] == ']' &&
                   (rest[1] == ' ' || rest[1] == 'x' || rest[1] == 'X') &&
                   (rest.size() == 3 || rest[3] == ' ');
        out.bullet = item;
        out.text = item + (out.task ? 5 : 1);
    }
    return out;
}

// "1. " or "1) " at `at`.
bool numbered(std::string_view line, size_t at) {
    size_t end = at;
    while (end < line.size() && std::isdigit(static_cast<unsigned char>(line[end])) != 0) {
        ++end;
    }
    return end > at && end + 1 < line.size() && (line[end] == '.' || line[end] == ')') &&
           line[end + 1] == ' ';
}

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

// Splits what was read in a joined paragraph back into its lines. `starts` and
// `from` say where the piece of each line begins, in the joined text and in the line.
void split(const InlineSpans& whole, const std::vector<std::string_view>& pieces,
           const std::vector<size_t>& starts, const std::vector<size_t>& from,
           std::vector<InlineSpans>& out) {
    const auto line_of = [&](size_t at) {
        return static_cast<size_t>(std::ranges::upper_bound(starts, at) - starts.begin()) - 1;
    };
    // An image or a formula cut by a line break stays as written.
    std::vector<size_t> cut;
    for (const LiveObject& object : whole.objects) {
        const size_t k = line_of(object.offset);
        const size_t local = object.offset - starts[k];
        if (local + object.length > pieces[k].size()) {
            cut.push_back(object.offset);
            continue;
        }
        out[k].objects.push_back(object);
        out[k].objects.back().offset = from[k] + local;
    }
    // Calls `add` with the part of [at, at + length) that falls in each line.
    const auto parts = [&](size_t at, size_t length, const auto& add) {
        for (size_t k = line_of(at); k < pieces.size() && starts[k] < at + length; ++k) {
            const size_t a = std::max(at, starts[k]);
            const size_t b = std::min(at + length, starts[k] + pieces[k].size());
            if (b > a) {
                add(k, from[k] + a - starts[k], b - a);
            }
        }
    };
    for (const HiddenMark& mark : whole.marks) {
        if (std::ranges::find(cut, mark.start) != cut.end()) {
            continue;
        }
        parts(mark.start, mark.length, [&](size_t k, size_t at, size_t length) {
            out[k].marks.push_back({at, length, mark.opening, mark.instead});
        });
    }
    for (const LiveStyle& style : whole.styles) {
        parts(style.offset, style.length, [&](size_t k, size_t at, size_t length) {
            out[k].styles.push_back({at, length, style.flags});
        });
    }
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
                   bool after_blank, const LineContext& context) {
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
    InlineSpans spans;
    Inline text(line, spans, context.links);
    const Prefix prefix = prefix_of(line);
    const auto done = [&] {
        out.marks = std::move(spans.marks);
        out.styles = std::move(spans.styles);
        out.objects = std::move(spans.objects);
        return out;
    };
    size_t at = 0;
    unsigned base = 0;
    // Quotes: each "> " disappears and a bar is drawn instead.
    while (at < prefix.quote_end) {
        const size_t next = line.find('>', at);
        const size_t end = next + 1 < line.size() && line[next + 1] == ' ' ? next + 2 : next + 1;
        text.hide(at, end - at, true);
        at = end;
        ++out.quote;
        base = kLiveQuote;
    }
    if ((after_blank || out.quote > 0) && is_rule(line.substr(at))) {
        out.rule = true;
        text.hide(at, line.size() - at, true);
        return done();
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
            return done();
        }
    }
    // Bullets and task boxes.
    if (const size_t item = prefix.bullet; item != std::string_view::npos) {
        const size_t length = prefix.task ? 5 : 1;
        // The editor draws the box on top: the character only makes room.
        const std::string_view glyph = prefix.task ? "\u2610" : "\u2022";
        text.hide(item, length, true, glyph);
        text.style(item, item + length, base | (prefix.task ? kLiveBox : kLiveMarker));
        if (prefix.task) {
            out.box = item + 3;
            out.done = line[item + 3] != ' ';
        }
        at = item + length;
    }
    if (context.joined != nullptr) {
        const InlineSpans& joined = *context.joined;
        spans.marks.insert(spans.marks.end(), joined.marks.begin(), joined.marks.end());
        spans.styles.insert(spans.styles.end(), joined.styles.begin(), joined.styles.end());
        spans.objects = joined.objects;
        return done();
    }
    text.parse(at, line.size(), base, 0);
    return done();
}

LinkDefinitions link_definitions(const std::vector<std::string_view>& lines) {
    LinkDefinitions out;
    MarkdownState state;
    for (size_t i = 0; i < lines.size(); ++i) {
        const bool outside = state.fence == '\0' && !state.comment && !state.front_matter;
        state = advance_markdown(lines[i], std::move(state), i == 0);
        const std::string_view line = lines[i].substr(prefix_of(lines[i]).quote_end);
        const size_t open = line.find_first_not_of(' ');
        if (!outside || open == std::string_view::npos || open > 3 || line[open] != '[') {
            continue;
        }
        const size_t close = matching(line, open, '[', ']');
        if (close == std::string_view::npos || close + 1 >= line.size() || line[close + 1] != ':') {
            continue;
        }
        const std::string_view label = line.substr(open + 1, close - open - 1);
        const std::string_view address = destination(line.substr(close + 2));
        if (!label.empty() && !label.starts_with('^') && !address.empty()) {
            out.try_emplace(normalised(label), address);  // the first one counts
        }
    }
    return out;
}

std::vector<std::shared_ptr<const InlineSpans>> paragraph_spans(
    const std::vector<std::string_view>& lines, const LinkDefinitions& links) {
    std::vector<std::shared_ptr<const InlineSpans>> out(lines.size());
    MarkdownState state;
    // The paragraph being collected.
    std::string joined;
    std::vector<std::string_view> pieces;
    std::vector<size_t> starts;
    std::vector<size_t> from;
    size_t first = 0;
    int quote = 0;
    const auto close = [&] {
        if (pieces.size() > 1 && joined.size() <= kMaxJoined &&
            joined.find_first_of("*_~`<[") != std::string::npos) {
            InlineSpans whole;
            Inline(joined, whole, &links).parse(0, joined.size(), quote > 0 ? kLiveQuote : 0U, 0);
            std::vector<InlineSpans> parts(pieces.size());
            split(whole, pieces, starts, from, parts);
            for (size_t k = 0; k < parts.size(); ++k) {
                out[first + k] = std::make_shared<const InlineSpans>(std::move(parts[k]));
            }
        }
        joined.clear();
        pieces.clear();
        starts.clear();
        from.clear();
    };
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string_view line = lines[i];
        const bool outside = state.fence == '\0' && !state.comment && !state.front_matter &&
                             !(i == 0 && line == "---");
        const size_t list = state.list;
        state = advance_markdown(line, std::move(state), i == 0);
        const Prefix prefix = prefix_of(line);
        const std::string_view body = trimmed(line.substr(prefix.quote_end));
        const bool prose = outside && state.fence == '\0' && !body.empty() &&
                           !body.starts_with("|") && !body.starts_with("<!--") &&
                           !body.starts_with("$$") && !is_rule(body) && !is_delimiter_row(body) &&
                           body.find_first_not_of('=') != std::string_view::npos;
        if (!prose) {
            close();
            continue;
        }
        const size_t indent = line.find_first_not_of(' ', prefix.quote_end);
        const bool heading = body.starts_with("#") && indent - prefix.quote_end <= 3;
        const bool item = prefix.bullet != std::string_view::npos || numbered(line, indent);
        const bool code = pieces.empty() && indent - prefix.quote_end >= list + 4;
        if (item || heading || code || prefix.quote != quote) {
            close();
        }
        if (heading || code) {
            continue;
        }
        const size_t start = std::min(line.find_first_not_of(" \t", prefix.text), line.size());
        if (pieces.empty()) {
            first = i;
            quote = prefix.quote;
        } else {
            joined += '\n';
        }
        starts.push_back(joined.size());
        from.push_back(start);
        pieces.push_back(line.substr(start));
        joined += line.substr(start);
    }
    close();
    return out;
}

std::vector<bool> indented_code_lines(const std::vector<std::string_view>& lines) {
    std::vector<bool> out(lines.size(), false);
    MarkdownState state;
    bool may_start = true;  // code cannot interrupt a paragraph
    bool inside = false;
    size_t blanks = 0;  // empty lines since the last code line
    for (size_t i = 0; i < lines.size(); ++i) {
        const bool outside = state.fence == '\0' && !state.comment && !state.front_matter &&
                             !(i == 0 && lines[i] == "---");
        const size_t list = state.list;
        state = advance_markdown(lines[i], std::move(state), i == 0);
        int depth = 0;
        const std::string_view body = lines[i].substr(quote_prefix(lines[i], 8, depth));
        const size_t text = body.find_first_not_of(" \t");
        if (!outside) {
            inside = false;
            may_start = state.fence == '\0';  // just after a closing fence
            continue;
        }
        if (text == std::string_view::npos) {
            may_start = true;
            ++blanks;
            continue;
        }
        size_t columns = 0;
        for (size_t c = 0; c < text; ++c) {
            columns += body[c] == '\t' ? 4 - (columns % 4) : 1;
        }
        if (columns >= list + 4 && (may_start || inside)) {
            out[i] = true;
            // The empty lines in the middle belong to the block.
            for (size_t j = i - blanks; inside && j < i; ++j) {
                out[j] = true;
            }
            inside = true;
        } else {
            inside = false;
            may_start = body[text] == '#';
        }
        blanks = 0;
    }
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
