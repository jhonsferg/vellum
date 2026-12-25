// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief The only code that reads or writes the settings file. */

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "app/config.h"

namespace vellum::app {

/// @brief Owns config.toml and the preferences read from it.
class ConfigManager {
   public:
    /// @brief `file` is read on the first reload().
    explicit ConfigManager(std::filesystem::path file) : file_(std::move(file)) {}

    /// @brief Preferences in force; the reference stays valid and follows reload().
    [[nodiscard]] const Config& get() const noexcept { return config_; }
    /// @brief Path of the settings file, to open it in the editor.
    [[nodiscard]] const std::filesystem::path& file() const noexcept { return file_; }

    /// @brief Reads the file again; true if its text changed. A file that is not TOML
    /// leaves the preferences as they were.
    bool reload(std::vector<std::string>& warnings);
    /// @brief Changes "table.key" in the file, keeping comments and everything else,
    /// then reloads. Returns what went wrong, or an empty string.
    [[nodiscard]] std::string set(std::string_view key, const ConfigValue& value);
    /// @brief Creates the commented template if there is no file.
    [[nodiscard]] std::string ensure_file() const;

   private:
    std::filesystem::path file_;
    std::string text_;
    Config config_;
};

}  // namespace vellum::app
