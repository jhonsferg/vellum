// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief System clipboard. */

#include <string>
#include <string_view>

namespace vellum::platform {

/// @brief Static wrapper over the system clipboard (through SDL3).
///
/// SDL_InitSubSystem(SDL_INIT_VIDEO) must have run (Window does it on
/// construction), because SDL ties the clipboard to the video subsystem.
class Clipboard {
   public:
    Clipboard() = delete;

    static void set_text(std::string_view text);  ///< Puts text on the clipboard.
    static std::string get_text();                ///< Text on the clipboard, or an empty string.
};

}  // namespace vellum::platform
