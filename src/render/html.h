// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Minimal HTML tokenizer. */

#include <map>
#include <string>
#include <string_view>
#include <vector>

// Minimal HTML tokenizer: enough for the HTML usual in a README. It is not a
// browser: no CSS or scripts.
namespace vellum::render::html {

/// @brief One token.
struct Token {
    /// @brief Kind of token.
    enum class Kind { Text, Open, Close };          ///< Kind of token.
    Kind kind = Kind::Text;                         ///< Kind of this token.
    std::string value;                              ///< text (entities decoded) or tag name
    std::map<std::string, std::string> attributes;  ///< Attributes of an opening tag.

    /// @brief Value of an attribute, or an empty string.
    [[nodiscard]] std::string attribute(const std::string& name) const {
        const auto found = attributes.find(name);
        return found == attributes.end() ? std::string() : found->second;
    }
};

/// @brief Splits HTML into text and tags.
[[nodiscard]] std::vector<Token> tokenize(std::string_view source);
/// @brief Replaces HTML entities with their characters.
[[nodiscard]] std::string decode_entities(std::string_view text);

}  // namespace vellum::render::html
