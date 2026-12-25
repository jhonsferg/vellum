// SPDX-License-Identifier: MIT
#include "render/markdown_highlighter.h"

#include <algorithm>
#include <cctype>

namespace vellum::render {

namespace {

size_t indent_of(std::string_view line) {
    size_t at = 0;
    while (at < line.size() && (line[at] == ' ' || line[at] == '\t')) {
        ++at;
    }
    return at;
}

size_t run_of(std::string_view line, size_t at, char c) {
    size_t n = 0;
    while (at + n < line.size() && line[at + n] == c) {
        ++n;
    }
    return n;
}

// Length of the opening mark of a code block, or 0. Inside a list item the
// mark may be indented up to its content.
size_t fence_at(std::string_view line, size_t list = 0) {
    const size_t at = indent_of(line);
    if (at > list + 3 || at >= line.size() || (line[at] != '`' && line[at] != '~')) {
        return 0;
    }
    const size_t n = run_of(line, at, line[at]);
    return n >= 3 ? n : 0;
}

bool closes(std::string_view line, const MarkdownState& state) {
    const size_t at = indent_of(line);
    if (at > state.list + 3 || at >= line.size() || line[at] != state.fence) {
        return false;
    }
    const size_t n = run_of(line, at, state.fence);
    return n >= state.fence_length &&
           line.find_first_not_of(" \t", at + n) == std::string_view::npos;
}

std::string language_of(std::string_view info) {
    std::string out;
    for (const char c : info) {
        if (c == ' ' || c == '\t' || c == '{') {
            if (!out.empty()) {
                break;
            }
            continue;
        }
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

// Column where the content of a list item starts, or 0 if the line is not one.
size_t item_column(std::string_view line) {
    size_t at = indent_of(line);
    size_t marker = at;
    while (marker < line.size() && marker - at < 9 &&
           std::isdigit(static_cast<unsigned char>(line[marker])) != 0) {
        ++marker;
    }
    const std::string_view bullets = marker > at ? ".)" : "-*+";
    if (marker + 1 >= line.size() || bullets.find(line[marker]) == std::string_view::npos ||
        line[marker + 1] != ' ') {
        return 0;
    }
    return marker + 2;
}

bool word(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 ||
           static_cast<unsigned char>(c) >= 0x80;
}

// Emphasis, code, links and HTML from `from` on.
void inline_spans(std::string_view line, size_t from, std::vector<MarkdownSpan>& out) {
    const auto add = [&](size_t start, size_t end, MarkdownStyle style) {
        out.push_back({start, end - start, style, SyntaxTokenType::Plain});
    };
    for (size_t i = from; i < line.size();) {
        const char c = line[i];
        if (c == '\\') {
            i += 2;
        } else if (c == '`') {
            const size_t n = run_of(line, i, '`');
            const size_t close = line.find(std::string(n, '`'), i + n);
            if (close != std::string_view::npos) {
                add(i, close + n, MarkdownStyle::Code);
                i = close + n;
            } else {
                i += n;
            }
        } else if (c == '[' || (c == '!' && i + 1 < line.size() && line[i + 1] == '[')) {
            const size_t open = c == '!' ? i + 1 : i;
            const size_t close = line.find(']', open + 1);
            const size_t end =
                close != std::string_view::npos && close + 1 < line.size() && line[close + 1] == '('
                    ? line.find(')', close + 2)
                    : std::string_view::npos;
            if (end != std::string_view::npos) {
                add(i, close + 1, MarkdownStyle::LinkText);
                add(close + 1, end + 1, MarkdownStyle::Url);
                i = end + 1;
            } else {
                i = open + 1;
            }
        } else if (c == '*' || c == '_') {
            const size_t n = std::min<size_t>(run_of(line, i, c), 2);
            // "_" inside a word (name_of_something) is not emphasis.
            const bool inside = c == '_' && i > 0 && word(line[i - 1]);
            const size_t start = i + n;
            const size_t close = inside || start >= line.size() || line[start] == ' '
                                     ? std::string_view::npos
                                     : line.find(std::string(n, c), start + 1);
            if (close != std::string_view::npos) {
                add(i, close + n, n == 2 ? MarkdownStyle::Bold : MarkdownStyle::Italic);
                i = close + n;
            } else {
                i += run_of(line, i, c);
            }
        } else if (c == '<') {
            const char next = i + 1 < line.size() ? line[i + 1] : '\0';
            const size_t close = line.find('>', i + 1);
            if (line.compare(i, 4, "<!--") == 0) {
                const size_t end = line.find("-->", i + 4);
                const size_t stop = end == std::string_view::npos ? line.size() : end + 3;
                add(i, stop, MarkdownStyle::Comment);
                i = stop;
            } else if (close != std::string_view::npos &&
                       (std::isalpha(static_cast<unsigned char>(next)) != 0 || next == '/')) {
                const bool url =
                    line.substr(i + 1, close - i - 1).find("://") != std::string_view::npos;
                add(i, close + 1, url ? MarkdownStyle::Url : MarkdownStyle::Html);
                i = close + 1;
            } else {
                ++i;
            }
        } else if (c == 'h' &&
                   (line.compare(i, 7, "http://") == 0 || line.compare(i, 8, "https://") == 0)) {
            const size_t end = std::min(line.find_first_of(" \t<>)", i), line.size());
            add(i, end, MarkdownStyle::Url);
            i = end;
        } else {
            ++i;
        }
    }
}

}  // namespace

size_t quote_prefix(std::string_view line, int most, int& depth) {
    size_t at = 0;
    depth = 0;
    while (depth < most) {
        const size_t mark = line.find_first_not_of(' ', at);
        if (mark == std::string_view::npos || mark - at > 3 || line[mark] != '>') {
            break;
        }
        at = mark + 1 < line.size() && line[mark + 1] == ' ' ? mark + 2 : mark + 1;
        ++depth;
    }
    return at;
}

MarkdownState advance_markdown(std::string_view line, MarkdownState state, bool first_line) {
    if (state.front_matter) {
        state.front_matter = line != "---" && line != "...";
        return state;
    }
    if (first_line && line == "---") {
        state.front_matter = true;
        return state;
    }
    if (state.fence != '\0') {
        int depth = 0;
        const size_t skip = quote_prefix(line, state.quote, depth);
        if (depth == state.quote) {
            if (closes(line.substr(skip), state)) {
                MarkdownState after;
                after.list = state.list;
                return after;
            }
            return state;
        }
        state = {};  // the quote that held the block ended
    }
    if (!state.comment) {
        int depth = 0;
        const std::string_view body = line.substr(quote_prefix(line, 8, depth));
        const size_t indent = indent_of(body);
        if (const size_t column = item_column(body); column > 0 && indent <= state.list + 3) {
            state.list = column;
        } else if (indent < body.size() && indent < state.list) {
            state.list = 0;
        }
        if (const size_t n = fence_at(body, state.list); n > 0) {
            state.fence = body[indent];
            state.fence_length = n;
            state.language = language_of(body.substr(indent + n));
            state.quote = depth;
            return state;
        }
    }
    // Comments that continue on the next line.
    size_t at = 0;
    for (;;) {
        const size_t found = line.find(state.comment ? "-->" : "<!--", at);
        if (found == std::string_view::npos) {
            return state;
        }
        at = found + (state.comment ? 3 : 4);
        state.comment = !state.comment;
    }
}

std::vector<MarkdownSpan> highlight_markdown(std::string_view line, const MarkdownState& state,
                                             bool first_line) {
    std::vector<MarkdownSpan> out;
    const auto add = [&](size_t start, size_t end, MarkdownStyle style) {
        if (end > start) {
            out.push_back({start, end - start, style, SyntaxTokenType::Plain});
        }
    };
    if (state.front_matter || (first_line && line == "---")) {
        add(0, line.size(), MarkdownStyle::Comment);
        return out;
    }
    int depth = 0;
    const size_t skip = state.fence != '\0' ? quote_prefix(line, state.quote, depth) : 0;
    if (state.fence != '\0' && depth == state.quote) {
        add(0, skip, MarkdownStyle::Quote);
        const std::string_view body = line.substr(skip);
        if (closes(body, state)) {
            add(skip, line.size(), MarkdownStyle::Fence);
            return out;
        }
        static const SyntaxHighlighter highlighter;
        // A huge line is not worth colouring.
        if (line.size() > 4000 || !SyntaxHighlighter::is_supported_language(state.language)) {
            add(skip, line.size(), MarkdownStyle::Code);
            return out;
        }
        for (const SyntaxToken& token : highlighter.highlight(body, state.language)) {
            if (token.type != SyntaxTokenType::Plain &&
                token.offset + token.length <= body.size()) {
                out.push_back(
                    {skip + token.offset, token.length, MarkdownStyle::Source, token.type});
            }
        }
        return out;
    }
    if (state.comment) {
        const size_t end = line.find("-->");
        if (end == std::string_view::npos) {
            add(0, line.size(), MarkdownStyle::Comment);
        } else {
            add(0, end + 3, MarkdownStyle::Comment);
            inline_spans(line, end + 3, out);
        }
        return out;
    }
    if (advance_markdown(line, state, first_line).fence != '\0') {
        add(0, line.size(), MarkdownStyle::Fence);
        return out;
    }
    size_t at = indent_of(line);
    if (at < line.size() && line[at] == '#') {
        const size_t n = run_of(line, at, '#');
        if (n <= 6 && (at + n == line.size() || line[at + n] == ' ')) {
            add(0, line.size(), MarkdownStyle::Heading);
            return out;
        }
    }
    // Rules and heading underlines: a single repeated sign.
    if (at < line.size() && std::string_view("-*_=").find(line[at]) != std::string_view::npos) {
        const std::string only{line[at], ' '};
        if (line.find_first_not_of(only, at) == std::string_view::npos &&
            std::ranges::count(line, line[at]) >= 3) {
            add(0, line.size(), MarkdownStyle::Marker);
            return out;
        }
    }
    if (at < line.size() && line[at] == '>') {
        add(at, line.size(), MarkdownStyle::Quote);
        return out;
    }
    if (at + 1 < line.size() && std::string_view("-*+").find(line[at]) != std::string_view::npos &&
        line[at + 1] == ' ') {
        add(at, at + 1, MarkdownStyle::Marker);
        at += 2;
        if (at + 2 < line.size() && line[at] == '[' && line[at + 2] == ']') {
            add(at, at + 3, MarkdownStyle::Marker);
            at += 3;
        }
    } else {
        size_t digits = 0;
        while (at + digits < line.size() && digits < 9 &&
               std::isdigit(static_cast<unsigned char>(line[at + digits])) != 0) {
            ++digits;
        }
        if (digits > 0 && at + digits < line.size() &&
            (line[at + digits] == '.' || line[at + digits] == ')')) {
            add(at, at + digits + 1, MarkdownStyle::Marker);
            at += digits + 1;
        }
    }
    inline_spans(line, at, out);
    return out;
}

}  // namespace vellum::render
