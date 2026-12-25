// SPDX-License-Identifier: MIT
#include "app/config.h"

#include <charconv>

namespace vellum::app {

namespace {

std::string_view trim(std::string_view s) {
    const size_t first = s.find_first_not_of(" \t\r");
    if (first == std::string_view::npos) {
        return {};
    }
    return s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
}

// Number within [low, high]; independent of the system locale.
bool number(std::string_view value, float low, float high, float& out) {
    float parsed = 0.0F;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (error != std::errc() || end != value.data() + value.size() ||
        !(parsed >= low && parsed <= high)) {
        return false;
    }
    out = parsed;
    return true;
}

std::string_view key_of(std::string_view line) {
    line = trim(line);
    const size_t equals = line.find('=');
    if (line.starts_with('#') || equals == std::string_view::npos) {
        return {};
    }
    return trim(line.substr(0, equals));
}

}  // namespace

Config Config::parse(std::string_view text, std::vector<std::string>& warnings) {
    Config config;
    size_t line_number = 0;
    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        end = end == std::string_view::npos ? text.size() : end;
        const std::string_view line = trim(text.substr(start, end - start));
        start = end + 1;
        ++line_number;
        if (line.empty() || line.starts_with('#')) {
            continue;
        }
        const std::string_view key = key_of(line);
        const std::string_view value =
            key.empty() ? std::string_view() : trim(line.substr(line.find('=') + 1));
        bool ok = !value.empty();
        if (!ok) {
            // no "key = value"
        } else if (key == "tema") {
            if (value == "sistema") {
                config.theme = ThemeMode::System;
            } else if (value == "claro") {
                config.theme = ThemeMode::Light;
            } else if (value == "oscuro") {
                config.theme = ThemeMode::Dark;
            } else {
                ok = false;
            }
        } else if (key == "fuente") {
            config.font = value;
        } else if (key == "fuente_mono") {
            config.mono_font = value;
        } else if (key == "tamano") {
            ok = number(value, 8.0F, 48.0F, config.font_size);
        } else if (key == "interlineado") {
            ok = number(value, 1.0F, 3.0F, config.line_height);
        } else if (key == "margen") {
            ok = number(value, 8.0F, 400.0F, config.margin);
        } else if (key == "ancho_lectura") {
            float width = 0.0F;
            ok = number(value, 0.0F, 10000.0F, width) && (width == 0.0F || width >= 200.0F);
            if (ok) {
                config.reading_width = width;
            }
        } else if (key == "autoguardado") {
            ok = value == "si" || value == "sí" || value == "no";
            if (ok) {
                config.autosave = value != "no";
            }
        } else if (key == "idioma") {
            ok = value == "es" || value == "en" || value == "sistema";
            if (ok) {
                config.language = value;
            }
        } else if (key == "corrector") {
            // The name of a dictionary folder, or "no".
            ok = !value.empty() && value.size() <= 16 &&
                 value.find_first_not_of(
                     "abcdefghijklmnopqrstuvwxyz"
                     "ABCDEFGHIJKLMNOPQRSTUVWXYZ_-") == std::string::npos;
            if (ok) {
                config.spelling = value;
            }
        } else if (key == "imagenes_remotas") {
            ok = value == "si" || value == "sí" || value == "no";
            if (ok) {
                config.remote_images = value != "no";
            }
        } else {
            ok = false;
        }
        if (!ok) {
            warnings.push_back("configuración, línea " + std::to_string(line_number) +
                               " no válida: " + std::string(line));
        }
    }
    return config;
}

std::string Config::template_text() {
    return "# Configuración de vellum. Se aplica al guardar.\n"
           "# Quita la \"#\" de una línea para cambiar su valor.\n\n"
           "# tema = sistema        (sistema, claro u oscuro)\n"
           "# fuente = sans-serif\n"
           "# fuente_mono = monospace\n"
           "# tamano = 16           (8 a 48)\n"
           "# interlineado = 1.55   (1 a 3)\n"
           "# margen = 24           (8 a 400)\n"
           "# ancho_lectura = 860   (ancho máximo del texto; 0 = toda la ventana)\n"
           "# imagenes_remotas = si\n"
           "# autoguardado = no\n"
           "# idioma = es      (es, en, sistema)\n"
           "# corrector = no   (no, es, en, fr, de, pt, it, ru, hi, ar, bn, id)\n";
}

std::string Config::with_value(std::string_view text, std::string_view key,
                               std::string_view value) {
    const std::string line = std::string(key) + " = " + std::string(value);
    std::string out;
    bool done = false;
    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        end = end == std::string_view::npos ? text.size() : end;
        const std::string_view current = text.substr(start, end - start);
        // Every occurrence: the last one wins, so none is left behind.
        if (key_of(current) == key) {
            out += line;
            done = true;
        } else {
            out += current;
        }
        out += '\n';
        start = end + 1;
    }
    if (!done) {
        out += line + '\n';
    }
    return out;
}

}  // namespace vellum::app
