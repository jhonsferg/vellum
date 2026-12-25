// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Reading and writing documents without losing data. */

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace vellum::app {

constexpr uintmax_t kMaxDocumentBytes = 32U * 1024U * 1024U;  ///< Largest document that is opened.

/// @brief What tells whether a file changed without reading it.
struct FileStamp {
    bool exists = false;                                ///< Whether the file exists.
    std::filesystem::file_time_type modified{};         ///< Last modification time.
    uintmax_t size = 0;                                 ///< Size in bytes.
    bool operator==(const FileStamp&) const = default;  ///< Field by field equality.
};

[[nodiscard]] FileStamp stamp_of(const std::string& path);  ///< Stamp of a file.

/// @brief Reads a text document. Rejects directories, binaries and huge files;
/// `error` explains why.
[[nodiscard]] std::optional<std::string> read_text(const std::string& path, std::string& error);

/// @brief Replaces the content of `path` atomically: either the new content is
/// there in full or the old one is intact.
///
/// Follows symbolic links, keeps permissions and respects read-only files.
/// `private_file` creates the file readable by its owner only.
/// @return The error, or an empty string.
[[nodiscard]] std::string write_atomic(const std::string& path, std::string_view data,
                                       bool private_file = false);

}  // namespace vellum::app
