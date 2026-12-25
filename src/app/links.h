// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Classification of link targets. */

#include <string>

namespace vellum::app {

/// @brief What to do when a link is clicked.
///
/// A document must not be able to run anything with a click: only web URLs,
/// e-mail and files of a list of passive formats leave the application.
struct LinkTarget {
    /// @brief Kind of target.
    enum class Kind {
        None,       // not followed
        Anchor,     // heading of the current document
        Web,        // browser or mail client
        Document,   // Markdown or text: opens in a tab
        External,   // file for the system viewer
        Directory,  // folder with a README
    };
    Kind kind = Kind::None;  ///< Kind of this target.
    std::string value;       ///< URL or absolute path
    std::string anchor;      ///< fragment of a link to another document
};

/// @brief Classifies the target of a link found in a document of `base_dir`.
[[nodiscard]] LinkTarget resolve_link(const std::string& url, const std::string& base_dir);

/// @brief What opens a local file from outside: a file:// URL with the reserved
/// characters encoded; on Windows, the path itself.
[[nodiscard]] std::string file_url(const std::string& path);

}  // namespace vellum::app
