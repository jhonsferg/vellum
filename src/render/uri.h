// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Paths and URLs of documents. */

#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>

// Path and URL utilities of Markdown documents.
namespace vellum::render::uri {

/// @brief Decodes %XX sequences.
[[nodiscard]] inline std::string percent_decode(std::string_view in) {
    std::string out;
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] == '%' && i + 2 < in.size() &&
            std::isxdigit(static_cast<unsigned char>(in[i + 1])) != 0 &&
            std::isxdigit(static_cast<unsigned char>(in[i + 2])) != 0) {
            const std::string hex(in.substr(i + 1, 2));
            out.push_back(static_cast<char>(std::strtol(hex.c_str(), nullptr, 16)));
            i += 2;
        } else {
            out.push_back(in[i]);
        }
    }
    return out;
}

/// @brief Lower-case scheme ("" for a path). A single letter is a Windows drive,
/// not a scheme.
[[nodiscard]] inline std::string scheme(std::string_view url) {
    std::string out;
    for (size_t i = 0; i < url.size(); ++i) {
        const auto c = static_cast<unsigned char>(url[i]);
        if (c == ':') {
            return out.size() > 1 ? out : std::string();
        }
        if (std::isalnum(c) == 0 && c != '+' && c != '-' && c != '.') {
            break;
        }
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return {};
}

/// @brief Whether the URL points to the network.
[[nodiscard]] inline bool is_remote(std::string_view url) {
    const std::string s = scheme(url);
    return s == "http" || s == "https" || url.starts_with("//");
}

/// @brief Local path `url` points to (without query or fragment), or "".
[[nodiscard]] inline std::filesystem::path local_path(std::string_view url,
                                                      const std::string& base_dir) {
    const std::string s = scheme(url);
    if (s == "file") {
        url.remove_prefix(5);
        if (url.starts_with("//")) {
            url.remove_prefix(2);
        }
    } else if (!s.empty() || url.starts_with("//")) {
        return {};
    }
    url = url.substr(0, url.find_first_of("?#"));
    std::string decoded = percent_decode(url);
    if (decoded.empty() || decoded.find('\0') != std::string::npos) {
        return {};
    }
#ifdef _WIN32
    // "file:///C:/x" leaves "/C:/x": the slash is not part of the path.
    if (s == "file" && decoded.size() > 2 && decoded[0] == '/' && decoded[2] == ':') {
        decoded.erase(0, 1);
    }
#endif
    std::filesystem::path path(decoded);
    if (path.is_relative() && !base_dir.empty()) {
        path = std::filesystem::path(base_dir) / path;
    }
    path = path.lexically_normal();
#ifdef _WIN32
    // Merely looking at "\\host\share\x" makes Windows sign in to that host with the
    // user's credentials, and documents are not trusted: a network path is followed
    // only from a document that is on that same host.
    const std::string host = path.root_name().string();
    if (host.starts_with("\\\\") &&
        (base_dir.empty() ||
         std::filesystem::path(base_dir).lexically_normal().root_name().string() != host)) {
        return {};
    }
#endif
    return path;
}

}  // namespace vellum::render::uri
