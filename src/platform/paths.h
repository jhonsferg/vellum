// SPDX-License-Identifier: MIT
/** @file
 *  @brief User and program folders on each system. */
#pragma once

#include <filesystem>
#include <vector>

namespace vellum::platform {

/// @brief Home folder; empty if the system does not report it.
std::filesystem::path home_folder();

/// @brief Settings: ~/.config/vellum on Linux, %APPDATA%\\vellum on Windows.
std::filesystem::path config_folder();

/// @brief Data that can be regenerated: ~/.cache/vellum or %LOCALAPPDATA%\\vellum.
std::filesystem::path cache_folder();

/// @brief Folder of the running executable; empty if it cannot be determined.
std::filesystem::path executable_folder();

/// @brief Roots of the drives on Windows ("C:\\"); empty where there is a single root.
std::vector<std::filesystem::path> drives();

long process_id();  ///< Identifier of the current process.

}  // namespace vellum::platform
