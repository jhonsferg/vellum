// SPDX-License-Identifier: MIT
#include "platform/paths.h"

#include <cstdlib>
#include <string>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace vellum::platform {

namespace fs = std::filesystem;

namespace {

fs::path from_env(const char* name) {
    const char* value = std::getenv(name);
    return value != nullptr && *value != '\0' ? fs::path(value) : fs::path();
}

#ifndef _WIN32
// An XDG folder: the variable if it holds an absolute path, else under the home.
fs::path xdg_folder(const char* variable, const char* fallback) {
    fs::path base = from_env(variable);
    if (!base.is_absolute()) {
        const fs::path home = from_env("HOME");
        base = home.empty() ? fs::path(fallback) : home / fallback;
    }
    return base / "vellum";
}
#endif

}  // namespace

fs::path home_folder() {
#ifdef _WIN32
    return from_env("USERPROFILE");
#else
    return from_env("HOME");
#endif
}

fs::path config_folder() {
#ifdef _WIN32
    const fs::path base = from_env("APPDATA");
    return base.empty() ? fs::path("vellum") : base / "vellum";
#else
    return xdg_folder("XDG_CONFIG_HOME", ".config");
#endif
}

fs::path state_folder() {
#ifdef _WIN32
    const fs::path base = from_env("LOCALAPPDATA");
    return base.empty() ? config_folder() / "state" : base / "vellum" / "state";
#else
    return xdg_folder("XDG_STATE_HOME", ".local/state");
#endif
}

fs::path cache_folder() {
#ifdef _WIN32
    const fs::path base = from_env("LOCALAPPDATA");
    std::error_code error;
    return (base.empty() ? fs::temp_directory_path(error) : base) / "vellum" / "cache";
#else
    return xdg_folder("XDG_CACHE_HOME", ".cache");
#endif
}

fs::path executable_folder() {
#ifdef _WIN32
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length =
            GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (length == 0) {
            return {};
        }
        if (length < path.size()) {
            path.resize(length);
            return fs::path(path).parent_path();
        }
        path.resize(path.size() * 2);
    }
#else
    std::error_code error;
    const fs::path self = fs::read_symlink("/proc/self/exe", error);
    return error ? fs::path() : self.parent_path();
#endif
}

std::vector<fs::path> drives() {
    std::vector<fs::path> roots;
#ifdef _WIN32
    const DWORD present = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if ((present & (1U << i)) != 0) {
            roots.emplace_back(std::string{static_cast<char>('A' + i), ':', '\\'});
        }
    }
#endif
    return roots;
}

long process_id() {
#ifdef _WIN32
    return static_cast<long>(GetCurrentProcessId());
#else
    return static_cast<long>(::getpid());
#endif
}

}  // namespace vellum::platform
