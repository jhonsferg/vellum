// SPDX-License-Identifier: MIT
// Preferences and theme.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "app/application.h"
#include "i18n/i18n.h"
#include "render/image_store.h"

namespace vellum::app {

std::string Application::config_path() const { return config_dir_ + "/config"; }

// Reads the file again if it changed.
void Application::load_config() {
    std::string error;
    const std::string text = read_text(config_path(), error).value_or(std::string());
    if (text == config_text_) {
        return;
    }
    config_text_ = text;
    std::vector<std::string> warnings;
    config_ = Config::parse(text, warnings);
    for (const std::string& warning : warnings) {
        std::fprintf(stderr, "vellum: %s\n", warning.c_str());
    }
    if (!warnings.empty()) {
        notify(warnings.front());
    }
    apply_config();
}

// Theme and typography from the configuration, the zoom and the system.
void Application::apply_config() {
    const bool light =
        config_.theme == ThemeMode::Light ||
        (config_.theme == ThemeMode::System && SDL_GetSystemTheme() == SDL_SYSTEM_THEME_LIGHT);
    theme_ = light ? render::light_theme() : render::default_theme();
    if (config_.font != "sans-serif") {
        theme_.proportional_font_family = config_.font;
    }
    if (config_.mono_font != "monospace") {
        theme_.monospace_font_family = config_.mono_font;
    }
    theme_.base_font_size = config_.font_size * zoom_;
    theme_.line_height_multiplier = config_.line_height;
    render::ImageStore::instance().set_remote_enabled(allow_remote_ && config_.remote_images);
    apply_spelling();
    apply_language();
    for (DocumentTab& tab : tabs_) {
        tab.paragraph_builder.invalidate();
    }
    document_renderer_.invalidate();
    if (!tabs_.empty()) {
        relayout();
    }
    needs_redraw_ = true;
}

// Side margin: the configured one, or whatever centres the reading column.
void Application::update_margin() {
    // The editor uses the full width, with line numbers on the left.
    if (chrome_.view_mode() == ui::ViewMode::Edit && !tabs_.empty()) {
        theme_.margin_x =
            render::DocumentRenderer::gutter_width(theme_, active_tab().text_buffer.content());
        return;
    }
    theme_.margin_x = config_.margin;
    if (config_.reading_width > 0.0F) {
        // The column grows with the zoom so that the text per line does not change.
        theme_.margin_x = std::max(
            theme_.margin_x,
            std::floor((compute_viewport().width - (config_.reading_width * zoom_)) / 2.0F));
    }
}

void Application::open_config() {
    const std::string path = config_path();
    if (!std::filesystem::exists(path)) {
        const std::string error = write_atomic(path, Config::template_text(), false);
        if (!error.empty()) {
            notify(tr("No se pudo crear la configuración: ") + tr(error));
            return;
        }
    }
    open_file_as_tab(path);
    if (chrome_.view_mode() == ui::ViewMode::Preview && active_tab().file_path == path) {
        toggle_view();  // in the preview the comments would look like headings
    }
}

// Changes one configuration key without touching the rest of the file.
bool Application::save_setting(const char* key, const std::string& value) {
    const std::string text = Config::with_value(
        config_text_.empty() ? Config::template_text() : config_text_, key, value);
    // If it is open with unsaved changes, do not write underneath it.
    const auto open = std::ranges::find(tabs_, config_path(), &DocumentTab::file_path);
    if (open != tabs_.end() && open->dirty) {
        notify(tr("Guarda la configuración antes de cambiarla desde el menú"));
        return false;
    }
    const std::string error = write_atomic(config_path(), text, false);
    if (!error.empty()) {
        notify(tr("No se pudo guardar la configuración: ") + tr(error));
        return false;
    }
    load_config();
    check_external_changes();
    return true;
}

void Application::cycle_theme() {
    const char* next = config_.theme == ThemeMode::System  ? "claro"
                       : config_.theme == ThemeMode::Light ? "oscuro"
                                                           : "sistema";
    if (save_setting("tema", next)) {
        notify(std::string(tr("Tema: ")) + next);
    }
}

}  // namespace vellum::app
