// SPDX-License-Identifier: MIT
#include "app/config_manager.h"

#include <system_error>

#include "app/file_io.h"

namespace vellum::app {

namespace fs = std::filesystem;

bool ConfigManager::reload(std::vector<std::string>& warnings) {
    std::error_code ignored;
    std::string error;
    const auto read = read_text(file_.string(), error);
    if (!read && fs::exists(file_, ignored)) {
        return false;  // there but unreadable for now
    }
    const std::string text = read.value_or(std::string());
    if (text == text_) {
        return false;
    }
    text_ = text;
    if (const auto config = Config::parse(text_, warnings)) {
        config_ = *config;
    }
    return true;
}

std::string ConfigManager::set(std::string_view key, const ConfigValue& value) {
    std::error_code ignored;
    std::string error;
    // Read again: what was edited by hand in the meantime must survive.
    std::optional<std::string> current = read_text(file_.string(), error);
    if (!current) {
        if (fs::exists(file_, ignored)) {
            return error;
        }
        current = Config::template_text();
    }
    const auto changed =
        Config::with_value(current->empty() ? Config::template_text() : *current, key, value);
    if (!changed) {
        return "el archivo no es TOML válido";
    }
    fs::create_directories(file_.parent_path(), ignored);
    error = write_atomic(file_.string(), *changed, false);
    if (error.empty()) {
        std::vector<std::string> warnings;
        reload(warnings);
    }
    return error;
}

std::string ConfigManager::ensure_file() const {
    std::error_code ignored;
    if (fs::exists(file_, ignored)) {
        return {};
    }
    fs::create_directories(file_.parent_path(), ignored);
    return write_atomic(file_.string(), Config::template_text(), false);
}

}  // namespace vellum::app
