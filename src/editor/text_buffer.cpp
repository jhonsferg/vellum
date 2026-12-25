// SPDX-License-Identifier: MIT
#include "editor/text_buffer.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace vellum::editor {

TextBuffer::TextBuffer(std::string initial_content) : buffer_(std::move(initial_content)) {
    size_ = buffer_.size();
    gap_start_ = size_;
    gap_end_ = size_;
}

void TextBuffer::move_gap_to(size_t pos) const noexcept {
    if (pos == gap_start_) {
        return;
    }
    const size_t gap_len = gap_end_ - gap_start_;
    if (pos < gap_start_) {
        const size_t count = gap_start_ - pos;
        std::memmove(buffer_.data() + pos + gap_len, buffer_.data() + pos, count);
        gap_start_ = pos;
        gap_end_ = pos + gap_len;
    } else {
        const size_t count = pos - gap_start_;
        std::memmove(buffer_.data() + gap_start_, buffer_.data() + gap_end_, count);
        gap_start_ = pos;
        gap_end_ = pos + gap_len;
    }
}

void TextBuffer::ensure_gap_capacity(size_t needed) {
    const size_t gap_len = gap_end_ - gap_start_;
    if (gap_len >= needed) {
        return;
    }

    const size_t old_capacity = buffer_.size();
    const size_t after_gap_len = old_capacity - gap_end_;
    const size_t new_gap_len = std::max(needed, std::max<size_t>(64, old_capacity));
    const size_t new_capacity = gap_start_ + new_gap_len + after_gap_len;

    std::string new_buffer(new_capacity, '\0');
    std::memcpy(new_buffer.data(), buffer_.data(), gap_start_);
    std::memcpy(new_buffer.data() + gap_start_ + new_gap_len, buffer_.data() + gap_end_,
                after_gap_len);

    buffer_ = std::move(new_buffer);
    gap_end_ = gap_start_ + new_gap_len;
}

void TextBuffer::insert(size_t pos, std::string_view text) {
    if (pos > size_) {
        throw std::out_of_range("TextBuffer::insert: pos fuera de rango");
    }
    if (text.empty()) {
        return;
    }

    move_gap_to(pos);
    ensure_gap_capacity(text.size());

    std::memcpy(buffer_.data() + gap_start_, text.data(), text.size());
    gap_start_ += text.size();
    size_ += text.size();
}

void TextBuffer::erase(size_t pos, size_t len) {
    if (pos > size_) {
        throw std::out_of_range("TextBuffer::erase: pos fuera de rango");
    }
    len = std::min(len, size_ - pos);
    if (len == 0) {
        return;
    }

    move_gap_to(pos);
    gap_end_ += len;
    size_ -= len;
}

std::string_view TextBuffer::content() const noexcept {
    move_gap_to(size_);
    return std::string_view(buffer_.data(), size_);
}

}  // namespace vellum::editor
