// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief User preferences file. */

#include <string>
#include <string_view>
#include <vector>

namespace vellum::app {

/// @brief Colour scheme preference.
enum class ThemeMode { System, Dark, Light };  ///< Colour scheme preference.

/// @brief User preferences (~/.config/vellum/config).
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
    std::string language = "es";          ///< es, en or sistema
    std::string spelling = "no";          ///< spell checker: no, es or en

    /// @brief Parses "key = value" lines; "#" at the start is a comment. What is not
    /// understood is ignored and explained in `warnings`.
    static Config parse(std::string_view text, std::vector<std::string>& warnings);
    /// @brief Content of the file created the first time.
    [[nodiscard]] static std::string template_text();
    /// @brief Changes (or adds) a key without touching the rest of the file.
    [[nodiscard]] static std::string with_value(std::string_view text, std::string_view key,
                                                std::string_view value);
};

}  // namespace vellum::app
