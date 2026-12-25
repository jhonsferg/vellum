// SPDX-License-Identifier: MIT
/** @file
 *  @brief User and program folders on each system. */
#pragma once

#include <filesystem>
#include <vector>

namespace vellum::platform {

/// @brief Home folder; empty if the system does not report it.
std::filesystem::path home_folder();

/// @brief Settings: $XDG_CONFIG_HOME/vellum (~/.config/vellum) on Linux,
/// %APPDATA%\\vellum on Windows.
std::filesystem::path config_folder();

/// @brief What the program remembers: $XDG_STATE_HOME/vellum
/// (~/.local/state/vellum) or %LOCALAPPDATA%\\vellum\\state.
std::filesystem::path state_folder();

/// @brief Data that can be regenerated: ~/.cache/vellum or
/// %LOCALAPPDATA%\\vellum\\cache.
std::filesystem::path cache_folder();

/// @brief Folder of the running executable; empty if it cannot be determined.
std::filesystem::path executable_folder();

/// @brief Roots of the drives on Windows ("C:\\"); empty where there is a single root.
std::vector<std::filesystem::path> drives();

long process_id();  ///< Identifier of the current process.

}  // namespace vellum::platform
