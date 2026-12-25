// SPDX-License-Identifier: MIT
#include "editor/text_ops.h"

#include <algorithm>

#include "editor/utf8.h"

namespace vellum::editor {

namespace {

enum class Kind { Word, Space, Newline, Other };

Kind kind_at(std::string_view text, size_t pos) {
    const auto first = static_cast<unsigned char>(text[pos]);
    if (first == '\n') {
        return Kind::Newline;
    }
    if (first == ' ' || first == '\t' || first == '\r') {
        return Kind::Space;
    }
    if (first < 0x80) {
        const bool word = (first >= '0' && first <= '9') || (first >= 'a' && first <= 'z') ||
                          (first >= 'A' && first <= 'Z') || first == '_';
        return word ? Kind::Word : Kind::Other;
    }
    char32_t code = first & (first >= 0xF0 ? 0x07U : first >= 0xE0 ? 0x0FU : 0x1FU);
    for (size_t i = pos + 1; i < text.size() && utf8::is_continuation(text[i]); ++i) {
        code = (code << 6U) | (static_cast<unsigned char>(text[i]) & 0x3FU);
    }
    // Latin punctuation (¿¡«»), typographic marks, symbols and emoji are not letters.
    const bool mark = (code < 0xC0) || code == 0xD7 || code == 0xF7 ||
                      (code >= 0x2000 && code <= 0x2BFF) || (code >= 0x3000 && code <= 0x303F) ||
                      code >= 0x1F000;
    return mark ? Kind::Other : Kind::Word;
}

struct Marker {
    size_t length = 0;  // bytes of the whole prefix
    std::string next;   // prefix for the next line
};

// List or quote prefix at the start of `line`.
Marker marker_of(std::string_view line) {
    size_t at = 0;
    while (at < line.size() && (line[at] == ' ' || line[at] == '\t')) {
        ++at;
    }
    const size_t indent = at;
    while (at < line.size() && line[at] == '>') {
        ++at;
        if (at < line.size() && line[at] == ' ') {
            ++at;
        }
    }
    const bool quoted = at > indent;
    const size_t quote_end = at;
    while (at < line.size() && line[at] == ' ') {
        ++at;
    }
    Marker marker;
    std::string bullet;
    if (at + 1 < line.size() && (line[at] == '-' || line[at] == '*' || line[at] == '+') &&
        line[at + 1] == ' ') {
        bullet = std::string(line.substr(at, 2));
        at += 2;
        if (at + 3 < line.size() && line[at] == '[' && line[at + 2] == ']' && line[at + 3] == ' ') {
            bullet += "[ ] ";
            at += 4;
        }
    } else {
        size_t digits = at;
        while (digits < line.size() && digits - at < 9 && line[digits] >= '0' &&
               line[digits] <= '9') {
            ++digits;
        }
        if (digits > at && digits + 1 < line.size() &&
            (line[digits] == '.' || line[digits] == ')') && line[digits + 1] == ' ') {
            const long number = std::stol(std::string(line.substr(at, digits - at)));
            bullet = std::to_string(number + 1) + line[digits] + ' ';
            at = digits + 2;
        }
    }
    if (bullet.empty()) {
        if (!quoted) {
            return {};
        }
        at = quote_end;
    }
    marker.length = at;
    const size_t prefix_end = bullet.empty() ? quote_end : line.find_first_not_of(' ', quote_end);
    marker.next = std::string(line.substr(0, prefix_end)) + bullet;
    return marker;
}

bool in_code_fence(std::string_view text, size_t pos) {
    bool inside = false;
    for (size_t start = 0; start < pos;) {
        const size_t end = line_end(text, start);
        std::string_view line = text.substr(start, end - start);
        line.remove_prefix(std::min(line.find_first_not_of(' '), line.size()));
        if (end < pos && (line.starts_with("```") || line.starts_with("~~~"))) {
            inside = !inside;
        }
        start = end + 1;
    }
    return inside;
}

}  // namespace

size_t line_start(std::string_view text, size_t pos) {
    pos = std::min(pos, text.size());
    while (pos > 0 && text[pos - 1] != '\n') {
        --pos;
    }
    return pos;
}

size_t line_end(std::string_view text, size_t pos) {
    const size_t end = text.find('\n', std::min(pos, text.size()));
    return end == std::string_view::npos ? text.size() : end;
}

size_t word_left(std::string_view text, size_t pos) {
    pos = std::min(pos, text.size());
    while (pos > 0 && kind_at(text, utf8::prev(text, pos)) == Kind::Space) {
        pos = utf8::prev(text, pos);
    }
    if (pos == 0) {
        return 0;
    }
    const Kind kind = kind_at(text, utf8::prev(text, pos));
    if (kind == Kind::Newline) {
        return utf8::prev(text, pos);
    }
    while (pos > 0 && kind_at(text, utf8::prev(text, pos)) == kind) {
        pos = utf8::prev(text, pos);
    }
    return pos;
}

size_t word_right(std::string_view text, size_t pos) {
    while (pos < text.size() && kind_at(text, pos) == Kind::Space) {
        pos = utf8::next(text, pos);
    }
    if (pos >= text.size()) {
        return text.size();
    }
    const Kind kind = kind_at(text, pos);
    if (kind == Kind::Newline) {
        return pos + 1;
    }
    while (pos < text.size() && kind_at(text, pos) == kind) {
        pos = utf8::next(text, pos);
    }
    return pos;
}

Range word_at(std::string_view text, size_t pos) {
    pos = std::min(pos, text.size());
    // At the end of a word, it refers to that word.
    if (pos > 0 && (pos == text.size() || kind_at(text, pos) != Kind::Word) &&
        kind_at(text, utf8::prev(text, pos)) == Kind::Word) {
        pos = utf8::prev(text, pos);
    }
    if (pos >= text.size() || kind_at(text, pos) == Kind::Newline) {
        return {pos, pos};
    }
    const Kind kind = kind_at(text, pos);
    Range range{pos, pos};
    while (range.start > 0 && kind_at(text, utf8::prev(text, range.start)) == kind) {
        range.start = utf8::prev(text, range.start);
    }
    while (range.end < text.size() && kind_at(text, range.end) == kind) {
        range.end = utf8::next(text, range.end);
    }
    return range;
}

Edit indent_lines(std::string_view text, size_t from, size_t to, bool outdent) {
    // A selection that ends right where a line starts does not include it.
    if (to > from && to <= text.size() && text[to - 1] == '\n') {
        --to;
    }
    const size_t begin = line_start(text, from);
    const size_t end = line_end(text, to);
    Edit edit{{begin, end}, {}};
    for (size_t start = begin;;) {
        const size_t stop = line_end(text, start);
        std::string_view line = text.substr(start, stop - start);
        if (outdent) {
            size_t cut = 0;
            if (line.starts_with('\t')) {
                cut = 1;
            } else {
                while (cut < 4 && cut < line.size() && line[cut] == ' ') {
                    ++cut;
                }
            }
            line.remove_prefix(cut);
        } else if (!line.empty()) {
            edit.text += "    ";
        }
        edit.text += line;
        if (stop >= end) {
            return edit;
        }
        edit.text += '\n';
        start = stop + 1;
    }
}

bool is_list_line(std::string_view text, size_t pos) {
    const size_t start = line_start(text, pos);
    return marker_of(text.substr(start, line_end(text, pos) - start)).length > 0;
}

Edit newline_at(std::string_view text, size_t pos) {
    pos = std::min(pos, text.size());
    const size_t start = line_start(text, pos);
    const size_t end = line_end(text, pos);
    const std::string_view line = text.substr(start, end - start);
    const Marker marker = marker_of(line);
    if (marker.length == 0 || pos - start < marker.length || in_code_fence(text, start)) {
        return {{pos, pos}, "\n"};
    }
    if (line.find_first_not_of(" \t\r", marker.length) == std::string_view::npos) {
        return {{start, end}, ""};  // empty item: the list ends
    }
    return {{pos, pos}, "\n" + marker.next};
}

}  // namespace vellum::editor
