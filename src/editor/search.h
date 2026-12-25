// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Case and accent insensitive text search. */

#include <cstddef>
#include <string_view>
#include <vector>

namespace vellum::editor {

/// @brief Range of bytes of a text.
struct Range {
    size_t start = 0;                               ///< byte offsets in the original text
    size_t end = 0;                                 ///< One past the last byte.
    bool operator==(const Range&) const = default;  ///< Field by field equality.
};

/// @brief Non-overlapping matches, ignoring case and accents ("ñ" does differ
/// from "n"). At most `limit`.
[[nodiscard]] std::vector<Range> find_all(std::string_view text, std::string_view query,
                                          size_t limit = 20000);

}  // namespace vellum::editor
