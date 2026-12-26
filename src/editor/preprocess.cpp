// SPDX-License-Identifier: MIT
#include "editor/preprocess.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <utility>
#include <vector>

#include "i18n/i18n.h"

namespace vellum::editor {

namespace {

std::vector<std::string_view> split(std::string_view text) {
    std::vector<std::string_view> lines;
    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        end = end == std::string_view::npos ? text.size() : end;
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

std::string_view strip(std::string_view s) {
    const size_t first = s.find_first_not_of(" \t\r");
    return first == std::string_view::npos
               ? std::string_view()
               : s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

// Tracks whether a line opens, closes or is inside a code block.
struct Fence {
    char mark = 0;
    size_t length = 0;
    bool code(std::string_view line) {
        const size_t indent = line.find_first_not_of(' ');
        if (indent == std::string_view::npos) {
            return mark != 0;
        }
        const std::string_view body = line.substr(indent);
        size_t run = 0;
        while (run < body.size() && body[run] == body[0]) {
            ++run;
        }
        if (mark != 0) {
            if (body[0] == mark && run >= length && strip(body.substr(run)).empty()) {
                mark = 0;
            }
            return true;
        }
        if ((body[0] == '`' || body[0] == '~') && run >= 3) {
            mark = body[0];
            length = run;
            return true;
        }
        return false;
    }
};

// "[^id]" starting at `at`: returns the id, or an empty view.
std::string_view reference_at(std::string_view text, size_t at) {
    if (text.substr(at, 2) != "[^") {
        return {};
    }
    const size_t close = text.find_first_of("] \t[", at + 2);
    if (close == std::string_view::npos || text[close] != ']' || close == at + 2 ||
        close - at > 66) {
        return {};
    }
    return text.substr(at + 2, close - at - 2);
}

// Number of lines taken by the front matter (0 if there is none).
size_t front_matter(const std::vector<std::string_view>& lines) {
    if (lines.empty() || strip(lines[0]) != "---") {
        return 0;
    }
    bool key = false;
    for (size_t i = 1; i < lines.size(); ++i) {
        const std::string_view line = strip(lines[i]);
        if (line == "---" || line == "...") {
            return key ? i + 1 : 0;
        }
        if (!key && !line.empty() && !line.starts_with('#')) {
            // The first line must be "key:"; otherwise it is a rule followed by text.
            const size_t colon = line.find(':');
            if (colon == std::string_view::npos || line.find(' ') < colon) {
                return 0;
            }
            key = true;
        }
    }
    return 0;
}

// Joins into one line each block opened and closed by a "$$" line.
bool join_math(std::vector<std::string_view>& lines, std::vector<std::string>& storage) {
    std::vector<std::string_view> out;
    std::vector<size_t> at;  // positions of `out` that point into `storage`
    Fence fence;
    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string_view line = lines[i];
        if (fence.code(line) || strip(line) != "$$" || line.find('$') > 3) {
            out.push_back(line);
            continue;
        }
        size_t close = i + 1;
        while (close < lines.size() && strip(lines[close]) != "$$") {
            ++close;
        }
        if (close >= lines.size()) {
            out.push_back(line);
            continue;
        }
        std::string formula(line.substr(0, line.find('$')));
        formula += "$$";
        for (size_t k = i + 1; k < close; ++k) {
            std::string_view part = strip(lines[k]);
            // A TeX comment would swallow the rest of the joined line.
            for (size_t c = 0; c < part.size(); ++c) {
                if (part[c] == '%' && (c == 0 || part[c - 1] != '\\')) {
                    part = part.substr(0, c);
                    break;
                }
            }
            formula += ' ';
            formula += part;
        }
        formula += " $$";
        at.push_back(out.size());
        storage.push_back(std::move(formula));
        out.emplace_back();
        i = close;
    }
    for (size_t k = 0; k < at.size(); ++k) {
        out[at[k]] = storage[k];
    }
    lines = std::move(out);
    return !storage.empty();
}

struct Note {
    std::string text;
    int number = 0;
};

}  // namespace

std::string preprocess(std::string_view source) {
    const std::vector<std::string_view> lines = split(source);
    const size_t meta = front_matter(lines);
    const bool notes_possible = source.find("[^") != std::string_view::npos;
    const bool math_possible = source.find("$$") != std::string_view::npos;
    if (meta == 0 && !notes_possible && !math_possible) {
        return std::string(source);
    }

    // First pass: set the definitions aside.
    std::map<std::string_view, Note> notes;
    std::vector<std::string_view> body;
    Fence fence;
    Note* open = nullptr;
    for (size_t i = meta; i < lines.size(); ++i) {
        const std::string_view line = lines[i];
        if (open != nullptr && (line.starts_with("    ") || line.starts_with('\t')) &&
            !strip(line).empty()) {
            open->text += ' ';
            open->text += strip(line);
            continue;
        }
        open = nullptr;
        if (!fence.code(line) && notes_possible) {
            const size_t indent = line.find_first_not_of(' ');
            if (indent != std::string_view::npos && indent <= 3) {
                const std::string_view id = reference_at(line, indent);
                const size_t after = indent + id.size() + 3;
                if (!id.empty() && after < line.size() && line[after] == ':') {
                    const auto [at, added] = notes.try_emplace(id);
                    if (added) {
                        at->second.text = strip(line.substr(after + 1));
                        open = &at->second;
                    }
                    continue;
                }
            }
        }
        body.push_back(line);
    }

    std::vector<std::string> joined;
    const bool math_joined = math_possible && join_math(body, joined);
    if (meta == 0 && notes.empty() && !math_joined) {
        return std::string(source);
    }

    std::string out;
    if (meta > 0) {
        out += "~~~~yaml\n";
        for (size_t i = 1; i + 1 < meta; ++i) {
            out += lines[i];
            out += '\n';
        }
        out += "~~~~\n\n";
    }

    // Second pass: number the references in order of appearance.
    std::vector<const Note*> used;
    fence = {};
    for (const std::string_view line : body) {
        if (fence.code(line) || notes.empty()) {
            out += line;
            out += '\n';
            continue;
        }
        size_t ticks = 0;  // inside inline code
        for (size_t i = 0; i < line.size();) {
            if (line[i] == '`') {
                size_t run = 0;
                while (i + run < line.size() && line[i + run] == '`') {
                    ++run;
                }
                ticks = ticks == 0 ? run : ticks == run ? 0 : ticks;
                out += line.substr(i, run);
                i += run;
                continue;
            }
            const std::string_view id = ticks == 0 && (i == 0 || line[i - 1] != '\\')
                                            ? reference_at(line, i)
                                            : std::string_view();
            const auto found = id.empty() ? notes.end() : notes.find(id);
            if (found == notes.end()) {
                out += line[i++];
                continue;
            }
            Note& note = found->second;
            if (note.number == 0) {
                used.push_back(&note);
                note.number = static_cast<int>(used.size());
            }
            const std::string number = std::to_string(note.number);
            out += "<sup>[\\[" + number + "\\]](#fn-" + number + ")</sup>";
            i += id.size() + 3;
        }
        out += '\n';
    }

    if (!used.empty()) {
        out += "\n---\n\n#### " + footnotes_title() + "\n\n";
        for (const Note* note : used) {
            const std::string number = std::to_string(note->number);
            out += number + ". " + note->text + " [↩](#fnref-" + number + ")\n";
        }
    }
    return out;
}

std::string_view code_language(std::string_view path) {
    constexpr std::pair<std::string_view, std::string_view> kLanguages[] = {
        {"toml", "toml"},     {"json", "json"}, {"yaml", "yaml"}, {"yml", "yaml"},
        {"ini", "ini"},       {"conf", "ini"},  {"xml", "xml"},   {"c", "c"},
        {"h", "cpp"},         {"cpp", "cpp"},   {"hpp", "cpp"},   {"py", "python"},
        {"js", "javascript"}, {"sh", "bash"},   {"css", "css"},   {"cmake", "cmake"}};
    const size_t dot = path.find_last_of("./\\");
    if (dot == std::string_view::npos || path[dot] != '.') {
        return {};
    }
    std::string extension(path.substr(dot + 1));
    for (char& c : extension) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    for (const auto& [known, language] : kLanguages) {
        if (extension == known) {
            return language;
        }
    }
    return {};
}

std::string preview_source(std::string_view source, std::string_view path) {
    const std::string_view language = code_language(path);
    if (language.empty()) {
        return preprocess(source);
    }
    // A fence longer than any run of backticks in the file.
    size_t longest = 2;
    size_t run = 0;
    for (const char c : source) {
        run = c == '`' ? run + 1 : 0;
        longest = std::max(longest, run);
    }
    const std::string fence(longest + 1, '`');
    std::string out = fence;
    out += language;
    out += '\n';
    out += source;
    if (!source.empty() && source.back() != '\n') {
        out += '\n';
    }
    out += fence + '\n';
    return out;
}

std::string footnotes_title() { return tr(std::string("Notas")); }

}  // namespace vellum::editor
