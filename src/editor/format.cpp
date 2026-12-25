// SPDX-License-Identifier: MIT
#include "editor/format.h"

#include <algorithm>
#include <cctype>
#include <vector>

#include "editor/text_ops.h"

namespace vellum::editor {

namespace {

// How many times in a row `c` appears just before `at`, not going before `after`.
size_t around(std::string_view text, size_t at, size_t after, char c) {
    size_t before = 0;
    while (before < at && text[at - 1 - before] == c) {
        ++before;
    }
    size_t behind = 0;
    while (after + behind < text.size() && text[after + behind] == c) {
        ++behind;
    }
    return std::min(before, behind);
}

// Length of the list, task or quote marker at the start of the line.
size_t block_prefix(std::string_view line, LinePrefix& found) {
    if (line.starts_with("- [ ] ") || line.starts_with("- [x] ")) {
        found = LinePrefix::Task;
        return 6;
    }
    if (line.starts_with("- ") || line.starts_with("* ") || line.starts_with("+ ")) {
        found = LinePrefix::Bullet;
        return 2;
    }
    if (line.starts_with("> ")) {
        found = LinePrefix::Quote;
        return 2;
    }
    size_t digits = 0;
    while (digits < line.size() && std::isdigit(static_cast<unsigned char>(line[digits])) != 0) {
        ++digits;
    }
    if (digits > 0 && line.substr(digits).starts_with(". ")) {
        found = LinePrefix::Numbered;
        return digits + 2;
    }
    return 0;
}

}  // namespace

FormatEdit toggle_wrap(std::string_view text, size_t from, size_t to, std::string_view marker) {
    to = std::min(to, text.size());
    from = std::min(from, to);
    if (from == to && from <= text.size()) {
        const Range word = word_at(text, from);
        const bool letters = word.end > word.start &&
                             (std::isalnum(static_cast<unsigned char>(text[word.start])) != 0 ||
                              static_cast<unsigned char>(text[word.start]) >= 0x80);
        if (letters) {
            from = word.start;
            to = word.end;
        }
    }
    const size_t n = marker.size();
    const std::string_view selected = text.substr(from, to - from);
    // The selection includes the markers.
    if (selected.size() >= 2 * n && selected.starts_with(marker) && selected.ends_with(marker)) {
        std::string inner(selected.substr(n, selected.size() - (2 * n)));
        const size_t end = from + inner.size();
        return {from, to, std::move(inner), from, end};
    }
    // The markers are just outside. With "*", only if they are not those of bold.
    bool wrapped = from >= n && text.substr(from - n, n) == marker && text.substr(to, n) == marker;
    if (wrapped && marker == "*") {
        const size_t run = around(text, from, to, '*');
        wrapped = run == 1 || run >= 3;
    }
    if (wrapped) {
        return {from - n, to + n, std::string(selected), from - n, to - n};
    }
    std::string out(marker);
    out += selected;
    out += marker;
    return {from, to, std::move(out), from + n, to + n};
}

FormatEdit toggle_prefix(std::string_view text, size_t from, size_t to, LinePrefix prefix) {
    to = std::min(to, text.size());
    from = std::min(from, to);
    const size_t start = line_start(text, from);
    // A selection that ends at the start of a line does not include it.
    const size_t last = to > from && to > 0 && text[to - 1] == '\n' ? to - 1 : to;
    const size_t end = line_end(text, last);
    std::vector<std::string_view> lines;
    for (size_t at = start;;) {
        const size_t stop = std::min(text.find('\n', at), end);
        lines.push_back(text.substr(at, stop - at));
        if (stop >= end) {
            break;
        }
        at = stop + 1;
    }

    size_t level = 0;  // of the first heading
    while (level < lines.front().size() && lines.front()[level] == '#') {
        ++level;
    }
    const bool all = std::ranges::all_of(lines, [&](std::string_view line) {
        LinePrefix found{};
        return line.empty() || (block_prefix(line, found) > 0 && found == prefix);
    });

    std::string out;
    size_t number = 0;
    for (size_t i = 0; i < lines.size(); ++i) {
        std::string_view line = lines[i];
        if (i > 0) {
            out += '\n';
        }
        if (prefix == LinePrefix::Heading) {
            const size_t first = line.find_first_not_of('#');
            line.remove_prefix(first == std::string_view::npos ? line.size() : first);
            if (line.starts_with(' ')) {
                line.remove_prefix(1);
            }
            const size_t next = level >= 3 ? 0 : level + 1;
            if (next > 0) {
                out += std::string(next, '#') + " ";
            }
        } else {
            if (line.empty() && lines.size() > 1) {
                continue;
            }
            LinePrefix found{};
            line.remove_prefix(block_prefix(line, found));
            if (!all) {
                switch (prefix) {
                    case LinePrefix::Bullet:
                        out += "- ";
                        break;
                    case LinePrefix::Numbered:
                        out += std::to_string(++number) + ". ";
                        break;
                    case LinePrefix::Task:
                        out += "- [ ] ";
                        break;
                    case LinePrefix::Quote:
                        out += "> ";
                        break;
                    case LinePrefix::Heading:
                        break;
                }
            }
        }
        out += line;
    }
    const size_t after = start + out.size();
    // With one line the cursor ends at its end; with several, all stay selected.
    return {start, end, std::move(out), lines.size() > 1 ? start : after, after};
}

FormatEdit insert_block(std::string_view text, size_t from, size_t to, std::string_view before,
                        std::string_view sample, std::string_view after) {
    to = std::min(to, text.size());
    from = std::min(from, to);
    const std::string_view inner = from < to ? text.substr(from, to - from) : sample;
    std::string out;
    // Whatever is missing to leave a blank line before and after.
    if (from > 0) {
        out += text[from - 1] != '\n' ? "\n\n" : from > 1 && text[from - 2] != '\n' ? "\n" : "";
    }
    out += before;
    const size_t start = from + out.size();
    out += inner;
    out += after;
    if (to >= text.size()) {
        out += "\n";
    } else if (text[to] != '\n') {
        out += "\n\n";
    } else if (to + 1 < text.size() && text[to + 1] != '\n') {
        out += "\n";
    }
    return {from, to, std::move(out), start, start + inner.size()};
}

FormatEdit make_link(std::string_view text, size_t from, size_t to) {
    to = std::min(to, text.size());
    from = std::min(from, to);
    std::string out = "[";
    out += text.substr(from, to - from);
    out += "](";
    const size_t url = from + out.size();
    out += "url)";
    return {from, to, std::move(out), url, url + 3};
}

}  // namespace vellum::editor
