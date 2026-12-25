// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Which graphics device to draw on when a machine has several. */

#include <string_view>

namespace vellum::render {

/// @brief Preference for a graphics device; the highest score is used.
///
/// The device that drives the screen wins: drawing on another one makes every
/// frame be copied between the two. When it is not known, a discrete one is
/// preferred.
/// @param screen_adapter Name of the device that drives the primary display,
/// empty when unknown.
/// @param device_name Name the graphics driver gives the candidate.
/// @param discrete Whether the candidate is a discrete GPU.
[[nodiscard]] constexpr int gpu_score(std::string_view screen_adapter, std::string_view device_name,
                                      bool discrete) noexcept {
    if (!screen_adapter.empty() && screen_adapter == device_name) {
        return 3;
    }
    return discrete ? 2 : 1;
}

/// @brief Whether NVIDIA's driver can be left unloaded: another vendor drives
/// the screen, so it would not be used, and loading it takes longer than the
/// rest of the start-up together.
[[nodiscard]] constexpr bool can_skip_nvidia(std::string_view screen_adapter) noexcept {
    return screen_adapter.find("AMD") != std::string_view::npos ||
           screen_adapter.find("Intel") != std::string_view::npos;
}

}  // namespace vellum::render
