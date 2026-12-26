// SPDX-License-Identifier: MIT
#include "app/application.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "app/legacy.h"
#include "app/links.h"
#include "editor/utf8.h"
#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRect.h"
#include "include/core/SkSurface.h"
#include "platform/clipboard.h"
#include "platform/paths.h"
#include "render/fonts.h"
#include "render/image_store.h"
#include "render/scrolling.h"
#ifdef VELLUM_ENABLE_SCRIPTING
#include "app/script.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkStream.h"
#include "include/encode/SkPngEncoder.h"
#endif

namespace vellum::app {

namespace utf8 = vellum::editor::utf8;

namespace {
constexpr int32_t kDefaultWindowWidth = 1280;
constexpr int32_t kDefaultWindowHeight = 800;
constexpr int64_t kBlinkMs = 500;
constexpr float kMinZoom = 0.5F;
constexpr float kMaxZoom = 3.0F;

// Embedded demo document, used when no file path is given. It deliberately
// exercises most node types mdcore/render support (headings of several levels,
// emphasis/bold/strikethrough, inline and block code, lists, quote, link, table,
// separator) as an end-to-end smoke test of the whole pipeline.
constexpr const char* kDemoMarkdown = R"md(# vellum

Bienvenido a **vellum**, un editor y visor de *Markdown* nativo construido
sobre Skia con aceleración GPU vía Vulkan.

## Características

- Renderizado con `Ganesh` sobre Vulkan
- Layout de texto con `SkParagraph`
- Parser Markdown propio en C (`mdcore`) sobre `md4c`
- Soporte ~~parcial~~ completo de GitHub Flavored Markdown
  - Listas con viñetas y numeradas
  - Tablas GFM
  - Código con resaltado de sintaxis 

### Lista ordenada

1. Primero se parsea el Markdown con `mdcore`
2. Se construye el AST arena-allocated
3. Se traduce a `SkParagraph` para layout
4. Se renderiza sobre la GPU con Skia/Ganesh

> Esta es una cita en bloque, para probar que los contenedores
> estructurales del AST se recorren correctamente.

### Tabla de ejemplo

| Componente   | Lenguaje | Estado        |
|--------------|----------|---------------|
| mdcore       | C11      | Funcional     |
| render       | C++20    | Funcional     |
| editor       | C++20    | Básico        |

Un [enlace de ejemplo](https://skia.org) y algo de `código inline`.

---

```
fn main() {
    println!("hola desde un bloque de código");
}
```

Fin del documento de demostración.
)md";

constexpr const char* kDemoMarkdownEnglish = R"md(# vellum

Welcome to **vellum**, a native *Markdown* viewer and editor drawn by the GPU.

## Features

- Rendering with `Ganesh` on Vulkan
- GitHub Flavored Markdown: tables, ~~almost~~ task lists and code
- Split view (`F8`), command palette (`Ctrl+K`) and spell checker

## Try it

1. Press `Ctrl+E` to edit
2. Press `Ctrl+O` to open a file

> Block quotes, math and diagrams work too.

| Key      | Action        |
|----------|---------------|
| `Ctrl+F` | Find          |
| `F11`    | Reading mode  |

A [sample link](https://skia.org).
)md";

}  // namespace

Application::Application(const std::vector<std::string>& paths, bool remote_images)
    : window_("vellum", kDefaultWindowWidth, kDefaultWindowHeight), gpu_context_(window_) {
    if (!gpu_context_.valid()) {
        // The settings are read later on, but the message must be in the user's language.
        std::vector<std::string> warnings;
        settings_.reload(warnings);
        set_language(configured_language());
        throw std::runtime_error(
            tr("No se pudo iniciar la tarjeta gráfica. vellum necesita un controlador con "
               "Vulkan: comprueba que está instalado y actualizado."));
    }

    // Downloads finish on another thread: set a flag and wake the loop.
    images_event_ = SDL_RegisterEvents(1);
    render::ImageStore::instance().set_on_loaded([this] {
        images_loaded_ = true;
        SDL_Event wake{};
        wake.type = images_event_;
        SDL_PushEvent(&wake);
    });
    allow_remote_ = remote_images;
    migrate_legacy(storage_.config, storage_);
    const auto wake = [this] {
        SDL_Event event{};
        event.type = images_event_;
        SDL_PushEvent(&event);
    };
    worker_ = std::make_unique<Worker>(wake);
    exporter_ = std::make_unique<Worker>(wake);
    find_spelling_dictionaries();
    apply_config();  // defaults, in case there is no file
    load_config();
    recovery_ = std::make_unique<Recovery>(storage_.recovery_folder().string());
    recent_files_.load(storage_.recent_file());
    setup_menu_callbacks();

    load_session();
    remember_tabs_ = paths.empty();
    if (paths.empty()) {
        restore_tabs();
    } else {
        for (const std::string& path : paths) {
            open_file_as_tab(path);
        }
        if (tabs_.empty()) {
            throw std::runtime_error(notice_);
        }
    }
    offer_recovery();
    if (tabs_.empty()) {
        add_tab(language() == Language::English ? kDemoMarkdownEnglish : kDemoMarkdown, {});
        active_tab().demo = true;
    }
    if (session_.zoom != 1.0F) {
        set_zoom(session_.zoom);
    }
}

DocumentTab& Application::active_tab() { return tabs_[active_tab_index_]; }

std::vector<std::string> Application::tab_display_names() const {
    std::vector<std::string> names;
    names.reserve(tabs_.size());
    for (const auto& tab : tabs_) {
        names.push_back(tab.display_name());
    }
    return names;
}

// ─── Tabs ────────────────────────────────────────────────────────

void Application::add_tab(std::string source, const std::string& path,
                          std::optional<render::ScrollAnchor> anchor, bool recent) {
    DocumentTab tab;
    tab.id = ++next_tab_id_;
    tab.paragraph_builder.set_lazy(true);
    tab.load(std::move(source), path);
    if (!tab.document.has_value()) {
        throw std::runtime_error(tr("No se pudo parsear el documento Markdown."));
    }
    tab.pending_anchor = anchor;
    tabs_.push_back(std::move(tab));
    active_tab_index_ = tabs_.size() - 1;
    if (!path.empty() && recent) {
        recent_files_.add(path);
        (void)recent_files_.save(storage_.recent_file());
        custom_menu_.update_recent_menu(recent_files_.paths());
    }
    selection_ = {};
    relayout();
}

void Application::activate_tab(size_t index) {
    if (index >= tabs_.size()) {
        return;
    }
    active_tab_index_ = index;
    selection_ = {};
    selecting_ = false;
    animating_ = false;
    hover_url_.clear();
    reload_changed_images();
    relayout();
    check_external_changes();
}

bool Application::confirm_discard(size_t index) {
    if (!tabs_[index].dirty) {
        return true;
    }
    const std::string message =
        "\"" + tabs_[index].display_name().substr(2) + tr("\" tiene cambios sin guardar.");
    const int choice = ask(tr("Cambios sin guardar"), message,
                           {{0, tr("Cancelar")}, {1, tr("Descartar")}, {2, tr("Guardar")}}, 0, 2);
    if (choice == 1) {
        return true;
    }
    if (choice != 2) {
        return false;
    }
    activate_tab(index);
    save_file();
    return !tabs_[index].dirty;
}

void Application::close_tab(size_t index) {
    if (index >= tabs_.size() || !confirm_discard(index)) {
        return;
    }
    forget_snapshot(tabs_[index]);
    remember_closed(tabs_[index]);
    tabs_.erase(tabs_.begin() + static_cast<ptrdiff_t>(index));
    if (active_tab_index_ > index) {
        --active_tab_index_;
    }
    if (tabs_.empty()) {
        add_tab(language() == Language::English ? kDemoMarkdownEnglish : kDemoMarkdown, {});
        active_tab().demo = true;
        return;
    }
    activate_tab(std::min(active_tab_index_, tabs_.size() - 1));
}

void Application::request_quit() {
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (!confirm_discard(i)) {
            return;
        }
    }
    save_session();
    recovery_->clear();
    running_ = false;
}

void Application::open_file_as_tab(const std::string& path) {
    const std::string full = std::filesystem::absolute(path).string();
    // If it is already open, only activate it (keeping its changes).
    for (size_t i = 0; i < tabs_.size(); ++i) {
        if (tabs_[i].file_path == full) {
            activate_tab(i);
            return;
        }
    }
    std::string error;
    std::optional<std::string> content = read_text(full, error);
    if (!content) {
        notify(tr("No se pudo abrir ") + full + ": " + tr(error));
        return;
    }
    // The untouched welcome tab gives its place to the first document.
    if (tabs_.size() == 1 && tabs_.front().demo && !tabs_.front().dirty) {
        tabs_.clear();
    }
    add_tab(std::move(*content), full);
}

// ─── Layout ──────────────────────────────────────────────────────

float Application::view_width() const { return static_cast<float>(gpu_context_.width()) / scale_; }

float Application::view_height() const {
    return static_cast<float>(gpu_context_.height()) / scale_;
}

render::ContentViewport Application::compute_viewport() const {
    render::ContentViewport vp;
    vp.x = outline_visible() ? ui::OutlinePanel::kWidth : 0.0F;
    vp.y = reading_mode_ ? 0.0F : ui::kTabsTop + ui::kTabBarHeight;
    vp.width = view_width() - vp.x;
    vp.height = view_height() - vp.y - (reading_mode_ ? 0.0F : ui::kStatusbarHeight);
    if (split_visible()) {
        vp.width = std::floor(vp.width / 2.0F);
    }
    return vp;
}

float Application::content_width() const {
    return compute_viewport().width - (2.0F * theme_.margin_x);
}

std::string Application::base_dir(const DocumentTab& tab) {
    return tab.file_path.empty() ? std::string()
                                 : std::filesystem::path(tab.file_path).parent_path().string();
}

// Updates the layout of the visible tab, keeping at the top what was being read.
void Application::relayout() {
    update_margin();
    if (split_visible()) {
        update_preview();
        scroll_to(active_tab().scroll_offset);
        synced_offset_ = -1.0F;
        return;
    }
    auto& tab = active_tab();
    auto& layout = tab.paragraph_builder;
    const bool preview = chrome_.view_mode() == ui::ViewMode::Preview;
    const auto anchor = render::capture_anchor(layout.blocks(), tab.scroll_offset);
    const float height_before = layout.content_height();
    layout.update(*tab.document, theme_, content_width(), base_dir(tab));
    if (preview && tab.pending_anchor) {
        const auto pending = *tab.pending_anchor;
        tab.pending_anchor.reset();
        scroll_to(render::anchor_offset(layout.blocks(), pending));
        return;
    }
    const bool moved = preview && height_before > 0.0F && height_before != layout.content_height();
    scroll_to(moved ? render::anchor_offset(layout.blocks(), anchor) : tab.scroll_offset);
}

float Application::content_height() {
    auto& tab = active_tab();
    if (chrome_.view_mode() == ui::ViewMode::Preview) {
        return tab.paragraph_builder.content_height();
    }
    const float text =
        document_renderer_.edit_content_height(theme_, content_width(), tab.text_buffer.content());
    // With typewriter mode the last line can also be centred.
    return typewriter_ ? text + (compute_viewport().height / 2.0F) : text;
}

void Application::scroll_to(float offset) {
    const float max_scroll = std::max(0.0F, content_height() - compute_viewport().height);
    active_tab().scroll_offset = std::clamp(offset, 0.0F, max_scroll);
    animating_ = false;
    follow_end_ = false;
    materialize_view();
    needs_redraw_ = true;
    update_hover(mouse_x_, mouse_y_);
}

// Builds the blocks that are about to be seen. Real heights replace the
// estimates without moving what is being read.
void Application::materialize_view() {
    if (chrome_.view_mode() != ui::ViewMode::Preview) {
        return;
    }
    auto& tab = active_tab();
    const float view = compute_viewport().height;
    const float adjusted = tab.paragraph_builder.ensure(tab.scroll_offset, view);
    const float max_scroll = std::max(0.0F, tab.paragraph_builder.content_height() - view);
    const float offset = std::clamp(adjusted, 0.0F, max_scroll);
    scroll_target_ += offset - tab.scroll_offset;
    tab.scroll_offset = offset;
    tab.reading = render::capture_anchor(tab.paragraph_builder.blocks(), offset);
}

// A local image changed (or appeared) on disk: lay the document out again.
void Application::reload_changed_images() {
    if (!render::ImageStore::instance().refresh_local()) {
        return;
    }
    for (DocumentTab& tab : tabs_) {
        tab.paragraph_builder.invalidate();
    }
}

// Like scroll_to(), but animated. Several presses in a row add up.
void Application::scroll_smooth(float delta) {
    const float max_scroll = std::max(0.0F, content_height() - compute_viewport().height);
    const float from = animating_ ? scroll_target_ : active_tab().scroll_offset;
    scroll_target_ = std::clamp(from + delta, 0.0F, max_scroll);
    // Going to the end chases the real end, which may move while building.
    follow_end_ = from + delta >= content_height();
    if (!animating_) {
        last_animation_ns_ = SDL_GetTicksNS();
    }
    animating_ = follow_end_ || scroll_target_ != active_tab().scroll_offset;
    needs_redraw_ = true;
}

void Application::animate_scroll() {
    const uint64_t now = SDL_GetTicksNS();
    // Capped so that a stall does not turn the animation into a jump.
    const float seconds = std::min(static_cast<float>(now - last_animation_ns_) * 1e-9F, 0.05F);
    last_animation_ns_ = now;
#ifdef VELLUM_ENABLE_SCRIPTING
    animation_frames_ms_.push_back(seconds * 1000.0F);
#endif
    const float max_scroll = std::max(0.0F, content_height() - compute_viewport().height);
    const float goal = follow_end_ ? max_scroll : std::min(scroll_target_, max_scroll);
    auto& offset = active_tab().scroll_offset;
    offset = render::approach(offset, goal, seconds);
    animating_ = offset != goal;
    follow_end_ = follow_end_ && animating_;
    materialize_view();
    needs_redraw_ = true;
    update_hover(mouse_x_, mouse_y_);
}

void Application::set_zoom(float zoom) {
    zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
    if (zoom == zoom_) {
        return;
    }
    zoom_ = zoom;
    theme_.base_font_size = config_.font_size * zoom;
    for (DocumentTab& tab : tabs_) {
        tab.paragraph_builder.invalidate();
    }
    document_renderer_.invalidate();
    relayout();
}

// New window size: applied once per loop iteration, even if several events
// have arrived.
void Application::apply_resize() {
    resize_pending_ = false;
    gpu_context_.resize(resize_width_, resize_height_);
    relayout();
}

void Application::reveal_caret() {
    auto& tab = active_tab();
    const SkRect caret = document_renderer_.edit_caret_rect(
        theme_, content_width(), tab.text_buffer.content(), tab.cursor.position);
    const float height = compute_viewport().height;
    float offset = tab.scroll_offset;
    if (typewriter_) {
        offset = caret.centerY() - (height / 2.0F);
    } else if (caret.top() < offset) {
        offset = caret.top() - 8.0F;
    } else if (caret.bottom() > offset + height) {
        offset = caret.bottom() - height + 8.0F;
    }
    scroll_to(offset);
    cursor_visible_ = true;
    last_cursor_toggle_ms_ = static_cast<int64_t>(SDL_GetTicks());
}

// ─── Main loop ───────────────────────────────────────────────────

int Application::run() {
#ifdef VELLUM_ENABLE_SCRIPTING
    const char* script_path = std::getenv("VELLUM_SCRIPT");
    script_ = std::make_unique<Script>(script_path != nullptr ? script_path : "");
    next_step_ms_ = static_cast<int64_t>(SDL_GetTicks()) + 1200;
#endif
    while (running_) {
        tick();
    }
    return 0;
}

void Application::tick() {
    // With nothing to paint, sleep until the next event or cursor blink.
    if (!needs_redraw_ && !animating_) {
        int timeout = chrome_.view_mode() == ui::ViewMode::Edit ? 100 : 500;
#ifdef VELLUM_ENABLE_SCRIPTING
        if ((script_ && script_->active())) {
            timeout = 20;
        }
#endif
        SDL_WaitEventTimeout(nullptr, timeout);
    }

    platform::InputEvent event;
    while (running_ && window_.poll_events(event)) {
        handle_event(event);
        // Any event (including re-exposure) repaints.
        needs_redraw_ = true;
    }

    worker_->deliver();
    exporter_->deliver();
    autosave();
    snapshot_unsaved();
    if (!notice_.empty() && SDL_GetTicks() >= notice_until_ms_) {
        notice_.clear();
        needs_redraw_ = true;
    }

    if (resize_pending_) {
        apply_resize();
    }
    // Moved to another screen, or its scale was changed.
    if (const float scale = window_.content_scale(); scale != scale_) {
        scale_ = scale;
        needs_redraw_ = true;
        relayout();
    }
    // Only the visible tab: the others are laid out when activated.
    if (images_loaded_.exchange(false)) {
        for (DocumentTab& tab : tabs_) {
            tab.paragraph_builder.invalidate();
        }
        document_renderer_.images_changed();
        relayout();
    }
    if (animating_) {
        animate_scroll();
    }

    const auto now_ms = static_cast<int64_t>(SDL_GetTicks());
    if (chrome_.view_mode() == ui::ViewMode::Edit && now_ms - last_cursor_toggle_ms_ >= kBlinkMs) {
        cursor_visible_ = !cursor_visible_;
        last_cursor_toggle_ms_ = now_ms;
        needs_redraw_ = true;
    }

#ifdef VELLUM_ENABLE_SCRIPTING
    if ((script_ && script_->active()) && now_ms >= next_step_ms_ && !animating_ &&
        !render::ImageStore::instance().busy() && !worker_->busy() && !exporter_->busy()) {
        script_->step([&](const std::string& command, const std::string& rest) {
            if (command == "shot") {
                pending_shot_ = rest;
            } else {
                script_command(command, rest);
            }
        });
        next_step_ms_ = now_ms + 150;
        needs_redraw_ = true;
    }
#endif

    tick_preview();

    if (!running_ || !needs_redraw_) {
        return;
    }

    SkSurface* surface = gpu_context_.begin_frame();
    if (surface == nullptr) {
        show_window();  // nothing to wait for: better seen than hidden
        SDL_Delay(16);
        return;
    }
    // The surface may have changed size without a previous event.
    draw_frame(surface->getCanvas());
#ifdef VELLUM_ENABLE_SCRIPTING
    if (!pending_shot_.empty()) {
        save_screenshot(surface, pending_shot_);
        pending_shot_.clear();
    }
#endif
    gpu_context_.end_frame();
    // While something is appearing more frames are needed.
    needs_redraw_ = custom_menu_.animating() || context_menu_.animating() || toolbar_.animating() ||
                    palette_.animating() || (message_dialog_ && message_dialog_->animating()) ||
                    (file_dialog_ && file_dialog_->animating()) ||
                    (!notice_.empty() && notice_fade_.running());
    show_window();
}

// The window appears already painted. It is painted once more afterwards,
// because what was presented while hidden may not reach the screen.
void Application::show_window() {
    if (!window_shown_) {
        window_.show();
        window_shown_ = true;
        needs_redraw_ = true;
    }
}

Application::~Application() {
    render::ImageStore::instance().set_on_loaded({});
    for (SDL_Cursor* cursor : cursors_) {
        if (cursor != nullptr) {
            SDL_DestroyCursor(cursor);
        }
    }
}

}  // namespace vellum::app
