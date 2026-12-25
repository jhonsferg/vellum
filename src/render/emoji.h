// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Emoji shortcodes. */

#include <string>
#include <string_view>

namespace vellum::render {

/// @brief Replaces the most common ":name:" codes with their emoji. Unknown
/// ones are left as they are.
std::string with_emoji(std::string_view text);

}  // namespace vellum::render
