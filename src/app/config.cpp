// SPDX-License-Identifier: MIT
#include "app/config.h"

#include <array>
#include <charconv>
#include <toml++/toml.hpp>

namespace vellum::app {

namespace {

// Number within [low, high].
bool number(const toml::node& node, float low, float high, float& out) {
    const std::optional<double> value = node.value<double>();
    if (!node.is_number() || !value || !(*value >= low && *value <= high)) {
        return false;
    }
    out = static_cast<float>(*value);
    return true;
}

bool boolean(const toml::node& node, bool& out) {
    const auto* value = node.as_boolean();
    if (value != nullptr) {
        out = value->get();
    }
    return value != nullptr;
}

bool text(const toml::node& node, std::string& out) {
    const auto* value = node.as_string();
    if (value == nullptr || value->get().empty()) {
        return false;
    }
    out = value->get();
    return true;
}

// One row per setting: a new one only has to be added here and to Config.
struct Setting {
    std::string_view table;
    std::string_view key;
    std::string_view example;  // default, as written in the template
    std::string_view help;
    bool (*read)(const toml::node&, Config&);
};

constexpr std::array kSettings{
    Setting{"appearance", "theme", "\"system\"", "system, light or dark",
            [](const toml::node& node, Config& config) {
                std::string name;
                if (!text(node, name)) {
                    return false;
                }
                if (name == "system") {
                    config.theme = ThemeMode::System;
                } else if (name == "light") {
                    config.theme = ThemeMode::Light;
                } else if (name == "dark") {
                    config.theme = ThemeMode::Dark;
                } else {
                    return false;
                }
                return true;
            }},
    Setting{"appearance", "font", "\"sans-serif\"", "document font family",
            [](const toml::node& node, Config& config) { return text(node, config.font); }},
    Setting{"appearance", "monospace_font", "\"monospace\"", "code font family",
            [](const toml::node& node, Config& config) { return text(node, config.mono_font); }},
    Setting{"appearance", "font_size", "16", "8 to 48",
            [](const toml::node& node, Config& config) {
                return number(node, 8.0F, 48.0F, config.font_size);
            }},
    Setting{"appearance", "line_height", "1.55", "1 to 3",
            [](const toml::node& node, Config& config) {
                return number(node, 1.0F, 3.0F, config.line_height);
            }},
    Setting{"appearance", "margin", "24", "8 to 400",
            [](const toml::node& node, Config& config) {
                return number(node, 8.0F, 400.0F, config.margin);
            }},
    Setting{"appearance", "reading_width", "860",
            "widest the text gets: 200 to 10000, or 0 for the whole window",
            [](const toml::node& node, Config& config) {
                float width = 0.0F;
                if (!number(node, 0.0F, 10000.0F, width) || (width != 0.0F && width < 200.0F)) {
                    return false;
                }
                config.reading_width = width;
                return true;
            }},
    Setting{"editor", "autosave", "false", "true or false",
            [](const toml::node& node, Config& config) { return boolean(node, config.autosave); }},
    Setting{"editor", "spelling", "\"off\"", "off, es, en, fr, de, pt, it, ru, hi, ar, bn or id",
            [](const toml::node& node, Config& config) {
                // The name of a dictionary folder, or "off".
                std::string code;
                if (!text(node, code) || code.size() > 16 ||
                    code.find_first_not_of("abcdefghijklmnopqrstuvwxyz"
                                           "ABCDEFGHIJKLMNOPQRSTUVWXYZ_-") != std::string::npos) {
                    return false;
                }
                config.spelling = code;
                return true;
            }},
    Setting{"general", "language", "\"es\"", "interface: es, en or system",
            [](const toml::node& node, Config& config) {
                std::string code;
                if (!text(node, code) || (code != "es" && code != "en" && code != "system")) {
                    return false;
                }
                config.language = code;
                return true;
            }},
    Setting{
        "network", "remote_images", "true", "true or false",
        [](const toml::node& node, Config& config) { return boolean(node, config.remote_images); }},
};

std::string literal(const ConfigValue& value) {
    if (const bool* on = std::get_if<bool>(&value)) {
        return *on ? "true" : "false";
    }
    if (const double* number_value = std::get_if<double>(&value)) {
        std::array<char, 32> buffer{};
        const auto end = std::to_chars(buffer.data(), buffer.data() + buffer.size(), *number_value);
        return {buffer.data(), end.ptr};
    }
    std::string out = "\"";
    for (const char c : std::get<std::string>(value)) {
        if (c == '"' || c == '\\') {
            out += '\\';
        }
        if (static_cast<unsigned char>(c) >= 0x20) {
            out += c;
        }
    }
    return out + '"';
}

// Byte offset of a toml++ position, whose column counts characters.
size_t offset_of(std::string_view source, const toml::source_position& at) {
    size_t offset = source.starts_with("\xEF\xBB\xBF") ? 3 : 0;
    for (auto line = at.line; line > 1; --line) {
        offset = source.find('\n', offset) + 1;
    }
    for (auto column = at.column; column > 1 && offset < source.size(); --column) {
        do {
            ++offset;
        } while (offset < source.size() &&
                 (static_cast<unsigned char>(source[offset]) & 0xC0U) == 0x80U);
    }
    return offset;
}

std::string_view line_at(std::string_view source, size_t start) {
    const size_t end = source.find('\n', start);
    std::string_view line = source.substr(start, end == std::string_view::npos ? end : end - start);
    const size_t first = line.find_first_not_of(" \t");
    return first == std::string_view::npos ? std::string_view() : line.substr(first);
}

// Where to add a key under the header that starts at `header`: after its commented
// example if there is one, otherwise right below the header.
size_t place_for(std::string_view source, size_t header, std::string_view key) {
    const std::string example = "# " + std::string(key) + " =";
    const size_t header_end = source.find('\n', header);
    if (header_end == std::string_view::npos) {
        return source.size();
    }
    for (size_t at = header_end + 1; at < source.size();) {
        const std::string_view line = line_at(source, at);
        const size_t end = source.find('\n', at);
        if (line.starts_with('[')) {
            break;
        }
        if (line.starts_with(example)) {
            return end == std::string_view::npos ? source.size() : end + 1;
        }
        if (end == std::string_view::npos) {
            break;
        }
        at = end + 1;
    }
    return header_end + 1;
}

}  // namespace

std::optional<Config> Config::parse(std::string_view source, std::vector<std::string>& warnings) {
    toml::table root;
    try {
        root = toml::parse(source);
    } catch (const toml::parse_error& error) {
        warnings.push_back("config.toml:" + std::to_string(error.source().begin.line) + ": " +
                           std::string(error.description()));
        return std::nullopt;
    }
    Config config;
    for (const auto& [table_name, node] : root) {
        const toml::table* table = node.as_table();
        if (table == nullptr) {
            warnings.push_back("config.toml: \"" + std::string(table_name.str()) +
                               "\" is not a known setting");
            continue;
        }
        for (const auto& [key, value] : *table) {
            const std::string name = std::string(table_name.str()) + "." + std::string(key.str());
            const Setting* setting = nullptr;
            for (const Setting& candidate : kSettings) {
                if (candidate.table == table_name.str() && candidate.key == key.str()) {
                    setting = &candidate;
                }
            }
            if (setting == nullptr) {
                warnings.push_back("config.toml: \"" + name + "\" is not a known setting");
            } else if (!setting->read(value, config)) {
                warnings.push_back("config.toml: \"" + name + "\" must be " +
                                   std::string(setting->help));
            }
        }
    }
    return config;
}

std::string Config::template_text() {
    std::string out =
        "# vellum settings, applied when the file is saved.\n"
        "# Remove the \"#\" in front of a line to change its value.\n";
    std::string_view table;
    for (const Setting& setting : kSettings) {
        if (setting.table != table) {
            table = setting.table;
            out += "\n[" + std::string(table) + "]\n";
        }
        out += "# " + std::string(setting.key) + " = " + std::string(setting.example) + "  # " +
               std::string(setting.help) + "\n";
    }
    return out;
}

std::optional<std::string> Config::with_value(std::string_view source, std::string_view key,
                                              const ConfigValue& value) {
    const size_t dot = key.find('.');
    if (dot == std::string_view::npos) {
        return std::nullopt;
    }
    const std::string_view table_name = key.substr(0, dot);
    const std::string_view name = key.substr(dot + 1);
    std::string out(source);
    try {
        const toml::table root = toml::parse(source);
        const toml::table* table = root[table_name].as_table();
        const toml::node* node = table == nullptr ? nullptr : table->get(name);
        if (node != nullptr) {
            const size_t begin = offset_of(source, node->source().begin);
            const size_t end = offset_of(source, node->source().end);
            out.replace(begin, end - begin, literal(value));
        } else {
            const std::string line = std::string(name) + " = " + literal(value) + "\n";
            const size_t header =
                table == nullptr ? 0 : offset_of(source, {table->source().begin.line, 1});
            if (table != nullptr && line_at(source, header).starts_with('[')) {
                const size_t at = place_for(source, header, name);
                const bool newline = at > 0 && out[at - 1] != '\n';
                out.insert(at, (newline ? "\n" : "") + line);
            } else if (table != nullptr) {
                // Written with dotted keys: add one more, before any header.
                out.insert(0, std::string(table_name) + "." + line);
            } else {
                if (!out.empty() && out.back() != '\n') {
                    out += '\n';
                }
                out += "\n[" + std::string(table_name) + "]\n" + line;
            }
        }
        // An inline table, for one, cannot be extended like that.
        (void)toml::parse(out);
    } catch (const toml::parse_error&) {
        return std::nullopt;
    }
    return out;
}

}  // namespace vellum::app
