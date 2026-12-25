// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Back and forward navigation. */

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "render/scrolling.h"

namespace vellum::app {

/// @brief Place a jump was made from.
struct Place {
    uint64_t tab = 0;             ///< Identifier of the tab.
    std::string path;             ///< to reopen it if the tab was closed
    render::ScrollAnchor anchor;  ///< Reading position.
};

/// @brief Back and forward, as in a browser.
class History {
   public:
    /// @brief Before jumping elsewhere: remembers the current place and forgets
    /// "forward".
    void visit(Place from) {
        push(back_, std::move(from));
        forward_.clear();
    }
    /// @brief Previous place, remembering the current one.
    std::optional<Place> back(Place current) { return move(back_, forward_, std::move(current)); }
    /// @brief Next place, remembering the current one.
    std::optional<Place> forward(Place current) {
        return move(forward_, back_, std::move(current));
    }

   private:
    static void push(std::vector<Place>& stack, Place place) {
        stack.push_back(std::move(place));
        if (stack.size() > 100) {
            stack.erase(stack.begin());
        }
    }
    static std::optional<Place> move(std::vector<Place>& from, std::vector<Place>& to,
                                     Place current) {
        if (from.empty()) {
            return std::nullopt;
        }
        Place target = std::move(from.back());
        from.pop_back();
        push(to, std::move(current));
        return target;
    }

    std::vector<Place> back_;
    std::vector<Place> forward_;
};

}  // namespace vellum::app
