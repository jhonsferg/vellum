// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Cursor and selection of the editor. */

#include <cstddef>

namespace vellum::editor {

/// @brief Cursor position and selection anchor inside a TextBuffer, as byte
/// offsets. There is no selection when position_ == selection_anchor_.
struct Cursor {
    size_t position = 0;          ///< Cursor position in bytes.
    size_t selection_anchor = 0;  ///< Other end of the selection.

    /// @brief Whether text is selected.
    [[nodiscard]] bool has_selection() const noexcept { return position != selection_anchor; }

    /// @brief Start of the selection.
    [[nodiscard]] size_t selection_start() const noexcept {
        return position < selection_anchor ? position : selection_anchor;
    }

    /// @brief End of the selection.
    [[nodiscard]] size_t selection_end() const noexcept {
        return position < selection_anchor ? selection_anchor : position;
    }
};

}  // namespace vellum::editor
