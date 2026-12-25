// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Scrolling geometry. */

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

#include "render/paragraph_builder.h"

// Scrolling geometry: visible blocks, stable position across relayouts,
// scrollbar and animation.
namespace vellum::render {

/// @brief Index of the first block whose bottom edge is below `y`.
[[nodiscard]] inline size_t first_block_below(const std::vector<ParagraphBlock>& blocks, float y) {
    const auto found = std::partition_point(
        blocks.begin(), blocks.end(),
        [y](const ParagraphBlock& block) { return block.top + block.height <= y; });
    return static_cast<size_t>(found - blocks.begin());
}

/// @brief Document point at the top of the screen, relative to a block so that it
/// survives a change of width or font size.
struct ScrollAnchor {
    size_t block = 0;       ///< Block at the top of the screen.
    float fraction = 0.0F;  ///< part of the block already scrolled past
};

/// @brief Anchor of the content at `offset`.
[[nodiscard]] inline ScrollAnchor capture_anchor(const std::vector<ParagraphBlock>& blocks,
                                                 float offset) {
    if (offset <= 0.0F || blocks.empty()) {
        return {};
    }
    const size_t i = std::min(first_block_below(blocks, offset), blocks.size() - 1);
    const float height = std::max(blocks[i].height, 1.0F);
    return {i, (offset - blocks[i].top) / height};
}

/// @brief Offset that shows the anchored content again.
[[nodiscard]] inline float anchor_offset(const std::vector<ParagraphBlock>& blocks,
                                         const ScrollAnchor& anchor) {
    if (blocks.empty() || (anchor.block == 0 && anchor.fraction <= 0.0F)) {
        return 0.0F;
    }
    const ParagraphBlock& block = blocks[std::min(anchor.block, blocks.size() - 1)];
    return block.top + (anchor.fraction * block.height);
}

/// @brief Maps `value` between two scroll ranges using matching points sorted by
/// the first one, interpolating between them.
[[nodiscard]] inline float map_position(const std::vector<std::pair<float, float>>& pairs,
                                        float value) {
    if (pairs.empty()) {
        return value;
    }
    for (size_t i = 1; i < pairs.size(); ++i) {
        if (value <= pairs[i].first) {
            const auto [from, to] = pairs[i - 1];
            const float span = pairs[i].first - from;
            const float ratio = span > 0.0F ? std::clamp((value - from) / span, 0.0F, 1.0F) : 1.0F;
            return to + (ratio * (pairs[i].second - to));
        }
    }
    return pairs.back().second;
}

/// @brief Scrollbar thumb.
struct Thumb {
    bool visible = false;  ///< Whether the scrollbar is needed.
    float top = 0.0F;      ///< relative to the viewport
    float height = 0.0F;   ///< Height of the thumb.
};

inline constexpr float kMinThumb = 32.0F;  ///< Shortest scrollbar thumb.

/// @brief Geometry of the scrollbar thumb.
[[nodiscard]] inline Thumb scrollbar_thumb(float viewport, float content, float offset) {
    if (viewport <= 0.0F || content <= viewport) {
        return {};
    }
    const float height = std::min(viewport, std::max(kMinThumb, viewport * viewport / content));
    const float travel = viewport - height;
    const float ratio = std::clamp(offset / (content - viewport), 0.0F, 1.0F);
    return {true, travel * ratio, height};
}

/// @brief Offset that places the top edge of the thumb at `top`.
[[nodiscard]] inline float offset_for_thumb(float viewport, float content, float top) {
    const Thumb thumb = scrollbar_thumb(viewport, content, 0.0F);
    const float travel = viewport - thumb.height;
    if (!thumb.visible || travel <= 0.0F) {
        return 0.0F;
    }
    return std::clamp(top / travel, 0.0F, 1.0F) * (content - viewport);
}

/// @brief Exponential approach to the target, independent of the frame rate.
/// @return The new position; it arrives exactly at the end.
[[nodiscard]] inline float approach(float position, float target, float seconds) {
    constexpr float kTau = 0.045F;
    const float next = position + ((target - position) * (1.0F - std::exp(-seconds / kTau)));
    return std::abs(target - next) < 0.5F ? target : next;
}

}  // namespace vellum::render
