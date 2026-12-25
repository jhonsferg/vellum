// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief State kept between runs. */

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace vellum::app {

/// @brief What is remembered between runs.
struct Session {
    /// @brief One saved tab.
    struct Tab {
        std::string path;                             ///< Path of the document.
        size_t block = 0;                             ///< reading position
        float fraction = 0.0F;                        ///< Part of the block scrolled past.
        bool operator==(const Tab&) const = default;  ///< Field by field equality.
    };

    int width = 0;              ///< 0: unknown
    int height = 0;             ///< Window height.
    bool maximized = true;      ///< Whether the window fills the screen; so on the first run.
    float zoom = 1.0F;          ///< Zoom factor.
    bool outline = false;       ///< Whether the side panel is open.
    bool files_panel = false;   ///< the side panel shows the folder
    bool split = false;         ///< the editor shows the document beside it
    bool focus = false;         ///< Focus mode.
    bool typewriter = false;    ///< Typewriter mode.
    bool live_editing = false;  ///< Live editing view.
    size_t active = 0;          ///< Index of the active tab.
    std::vector<Tab> tabs;      ///< Saved tabs.

    [[nodiscard]] std::string serialize() const;  ///< Text form of the session.
    /// @brief Ignores what it does not understand; out-of-range values are dropped.
    static Session parse(std::string_view text);
};

}  // namespace vellum::app
