// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief UTF-8 helpers. */

#include <cstddef>
#include <string_view>

/// @brief Minimal UTF-8 helpers. The editor buffer and block texts use byte
/// offsets; SkParagraph uses UTF-16 units.
namespace vellum::editor::utf8 {

/// @brief Whether the byte continues a character.
[[nodiscard]] inline bool is_continuation(char c) noexcept {
    return (static_cast<unsigned char>(c) & 0xC0U) == 0x80U;
}

/// @brief Offset where the character before `pos` starts (0 if none).
[[nodiscard]] inline size_t prev(std::string_view s, size_t pos) noexcept {
    if (pos > s.size()) {
        pos = s.size();
    }
    if (pos == 0) {
        return 0;
    }
    --pos;
    while (pos > 0 && is_continuation(s[pos])) {
        --pos;
    }
    return pos;
}

/// @brief Offset where the character after `pos` starts (size() if none).
[[nodiscard]] inline size_t next(std::string_view s, size_t pos) noexcept {
    if (pos >= s.size()) {
        return s.size();
    }
    ++pos;
    while (pos < s.size() && is_continuation(s[pos])) {
        ++pos;
    }
    return pos;
}

/// @brief Number of UTF-16 units taken by `s`.
[[nodiscard]] inline size_t utf16_length(std::string_view s) noexcept {
    size_t n = 0;
    for (char c : s) {
        if (!is_continuation(c)) {
            n += static_cast<unsigned char>(c) >= 0xF0U ? 2U : 1U;
        }
    }
    return n;
}

/// @brief Byte offset that corresponds to `units` UTF-16 units.
[[nodiscard]] inline size_t byte_offset(std::string_view s, size_t units) noexcept {
    size_t pos = 0;
    size_t seen = 0;
    while (pos < s.size() && seen < units) {
        seen += static_cast<unsigned char>(s[pos]) >= 0xF0U ? 2U : 1U;
        pos = next(s, pos);
    }
    return pos;
}

}  // namespace vellum::editor::utf8
