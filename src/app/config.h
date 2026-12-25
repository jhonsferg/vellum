// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief User preferences and their TOML form. */

#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace vellum::app {

/// @brief Colour scheme preference.
enum class ThemeMode { System, Dark, Light };  ///< Colour scheme preference.

/// @brief A value to write in the settings file.
using ConfigValue = std::variant<bool, double, std::string>;

/// @brief User preferences. ConfigManager is what reads and writes the file.
struct Config {
    ThemeMode theme = ThemeMode::System;  ///< Light, dark or following the system.
    std::string font = "sans-serif";      ///< Document font family.
    std::string mono_font = "monospace";  ///< Code font family.
    float font_size = 16.0F;              ///< Font size.
    float line_height = 1.55F;            ///< Line height factor.
    float margin = 24.0F;                 ///< Side margin.
    float reading_width = 860.0F;         ///< 0: the whole window
    bool remote_images = true;            ///< Whether remote images are downloaded.
    bool autosave = false;                ///< Whether to save automatically.
    std::string language = "es";          ///< es, en or system
    std::string spelling = "off";         ///< spell checker: off or a dictionary code

    /// @brief Reads TOML text. A setting that is not understood keeps its default and
    /// is explained in `warnings`; nothing is returned if the text is not TOML.
    static std::optional<Config> parse(std::string_view text, std::vector<std::string>& warnings);
    /// @brief Content of the file created the first time.
    [[nodiscard]] static std::string template_text();
    /// @brief Changes (or adds) "table.key" without touching the rest of the text,
    /// comments included; nothing if it cannot be done safely.
    [[nodiscard]] static std::optional<std::string> with_value(std::string_view text,
                                                               std::string_view key,
                                                               const ConfigValue& value);
};

}  // namespace vellum::app
