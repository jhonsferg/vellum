// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Gap buffer holding the edited text. */

#include <cstddef>
#include <string>
#include <string_view>

namespace vellum::editor {

/// @brief Editable text buffer backed by a gap buffer.
///
/// The storage is one contiguous block with a gap (a region with no logical
/// content) that is moved to the cursor before each edit. While successive edits
/// happen near the same position (the common case when typing), insert() and
/// erase() are amortised O(1) instead of O(n).
class TextBuffer {
   public:
    TextBuffer() = default;
    explicit TextBuffer(std::string initial_content);  ///< Creates a buffer with a content.

    void insert(size_t pos, std::string_view text);  ///< Inserts text at a byte offset.
    void erase(size_t pos, size_t len);              ///< Removes `len` bytes from `pos`.

    [[nodiscard]] std::string_view content() const noexcept;  ///< The whole text as one view.
    /// @brief Length in bytes.
    [[nodiscard]] size_t size() const noexcept { return size_; }

   private:
    void move_gap_to(size_t pos) const noexcept;
    void ensure_gap_capacity(size_t needed);

    // buffer_[0, gap_start_) and buffer_[gap_end_, buffer_.size()) are the text;
    // buffer_[gap_start_, gap_end_) is the gap. `mutable` because content() has to
    // move the gap (without changing the logical content) from a const method.
    mutable std::string buffer_;
    mutable size_t gap_start_ = 0;
    mutable size_t gap_end_ = 0;
    size_t size_ = 0;
};

}  // namespace vellum::editor
