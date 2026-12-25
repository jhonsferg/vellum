// SPDX-License-Identifier: MIT
/** @file
 *  @brief Interface strings. The key is the Spanish text, so that code reads as
 *  the screen looks, and anything without a translation shows in Spanish. */
#pragma once

#include <string>
#include <string_view>

namespace vellum {

/// @brief Interface language.
enum class Language { Spanish, English };  ///< Interface language.

void set_language(Language language);  ///< Sets the interface language.
[[nodiscard]] Language language();     ///< Current interface language.

[[nodiscard]] const char* tr(const char* spanish);         ///< Translation of a Spanish string.
[[nodiscard]] std::string tr(const std::string& spanish);  ///< Translation of a Spanish string.

}  // namespace vellum
