// SPDX-License-Identifier: MIT
#include "editor/search.h"

#include <string>

namespace vellum::editor {

namespace {

// Decodes one code point; stray bytes are returned as they are.
char32_t decode(std::string_view s, size_t& pos) {
    const auto first = static_cast<unsigned char>(s[pos++]);
    int extra = first >= 0xF0U ? 3 : first >= 0xE0U ? 2 : first >= 0xC0U ? 1 : 0;
    char32_t code = extra == 0 ? first : first & (0x3FU >> extra);
    for (; extra > 0 && pos < s.size() && (static_cast<unsigned char>(s[pos]) & 0xC0U) == 0x80U;
         --extra, ++pos) {
        code = (code << 6U) | (static_cast<unsigned char>(s[pos]) & 0x3FU);
    }
    return code;
}

// Lower case and without accent.
char32_t fold(char32_t c) {
    if (c < 0x80) {
        return c >= 'A' && c <= 'Z' ? c + 32 : c;
    }
    if (c >= 0xC0 && c <= 0xFF && c != 0xD7 && c != 0xF7) {
        // Latin-1, from À to ÿ. A dot marks those with no base letter.
        static constexpr std::string_view kBase =
            "aaaaaa.ceeeeiiii..ooooo.ouuuuy..aaaaaa.ceeeeiiii..ooooo.ouuuuy.y";
        const char base = kBase[c - 0xC0];
        if (base != '.') {
            return static_cast<char32_t>(base);
        }
        return c <= 0xDE ? c + 32 : c;
    }
    if (c >= 0x100 && c <= 0x17F) {
        // Latin Extended-A: upper/lower case pairs of the same base letter.
        static constexpr std::string_view kBase =
            "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkklllllllllln"
            "nnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
        return static_cast<char32_t>(kBase[c - 0x100]);
    }
    if ((c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) {
        return c + 32;  // Greek and Cyrillic
    }
    return c;
}

bool is_combining(char32_t c) {
    return c >= 0x300 && c <= 0x36F && c != 0x303;  // the tilde of "ñ" is kept
}

struct Folded {
    std::u32string text;
    std::vector<size_t> start;  // byte where each character starts
    std::vector<size_t> end;
};

Folded folded(std::string_view s) {
    Folded out;
    for (size_t pos = 0; pos < s.size();) {
        const size_t from = pos;
        char32_t c = decode(s, pos);
        if (is_combining(c)) {
            if (!out.end.empty()) {
                out.end.back() = pos;  // the accent belongs to the previous character
            }
            continue;
        }
        if (c == 0x303 && !out.text.empty() && out.text.back() == U'n') {
            out.text.back() = U'ñ';  // "n" + combining tilde
            out.end.back() = pos;
            continue;
        }
        out.text.push_back(fold(c));
        out.start.push_back(from);
        out.end.push_back(pos);
    }
    return out;
}

}  // namespace

std::vector<Range> find_all(std::string_view text, std::string_view query, size_t limit) {
    std::vector<Range> found;
    const std::u32string needle = folded(query).text;
    if (needle.empty()) {
        return found;
    }
    const Folded haystack = folded(text);
    for (size_t at = haystack.text.find(needle); at != std::u32string::npos && found.size() < limit;
         at = haystack.text.find(needle, at + needle.size())) {
        found.push_back({haystack.start[at], haystack.end[at + needle.size() - 1]});
    }
    return found;
}

}  // namespace vellum::editor
