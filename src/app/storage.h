// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Where each kind of user data lives. */

#include <filesystem>

#include "platform/paths.h"

namespace vellum::app {

/// @brief The folders of one user and the files inside them.
///
/// Every file vellum keeps is named here: a new feature that needs one adds it to
/// this struct.
struct Storage {
    std::filesystem::path config;  ///< What the user chooses.
    std::filesystem::path state;   ///< What vellum remembers.
    std::filesystem::path cache;   ///< What can be deleted at any time.

    /// @brief The folders of the current user.
    [[nodiscard]] static Storage standard() {
        return {platform::config_folder(), platform::state_folder(), platform::cache_folder()};
    }

    /// @brief Settings; only ConfigManager reads or writes it.
    [[nodiscard]] std::filesystem::path config_file() const { return config / "config.toml"; }
    /// @brief Words added to the spell checker.
    [[nodiscard]] std::filesystem::path dictionary_file() const {
        return config / "dictionary.txt";
    }
    /// @brief Window, view and open tabs.
    [[nodiscard]] std::filesystem::path session_file() const { return state / "session.toml"; }
    /// @brief Recently opened files.
    [[nodiscard]] std::filesystem::path recent_file() const { return state / "recent.toml"; }
    /// @brief Copies of unsaved work.
    [[nodiscard]] std::filesystem::path recovery_folder() const { return state / "recovery"; }
    /// @brief Temporary copies made while exporting.
    [[nodiscard]] std::filesystem::path export_folder() const { return cache / "export"; }
};

}  // namespace vellum::app
