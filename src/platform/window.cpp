// SPDX-License-Identifier: MIT
#include "platform/window.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace vellum::platform {

namespace {

// Number of live windows, so that the SDL video subsystem is initialised and
// shut down exactly once however many Window objects are created. It is
// internal mutable state (anonymous namespace) needed to reference-count a
// process-wide resource (SDL_InitSubSystem/SDL_QuitSubSystem).
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::atomic<int> g_window_count{0};

// Increments the window count and initialises SDL_INIT_VIDEO the first time.
// Returns false (undoing the increment) if initialisation fails.
bool ensure_video_subsystem() {
    const bool need_init = (g_window_count.fetch_add(1) == 0);
    if (need_init && !SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        g_window_count.fetch_sub(1);
        return false;
    }
    return true;
}

int scaled(int value, float factor) {
    return static_cast<int>(std::lround(static_cast<float>(value) * factor));
}

void release_video_subsystem() {
    if (g_window_count.fetch_sub(1) == 1) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
}

}  // namespace

Window::Window(std::string_view title, int32_t width, int32_t height) {
    if (!ensure_video_subsystem()) {
        throw std::runtime_error(std::string("SDL_InitSubSystem(SDL_INIT_VIDEO) falló: ") +
                                 SDL_GetError());
    }

    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE;
#ifdef _WIN32
    flags |= SDL_WINDOW_HIDDEN;
#endif
    window_ = SDL_CreateWindow(std::string(title).c_str(), width, height, flags);
    if (window_ == nullptr) {
        // No real handle was obtained: give the reference back here (destroy() only
        // acts when window_ != nullptr).
        release_video_subsystem();
        throw std::runtime_error(std::string("SDL_CreateWindow falló: ") + SDL_GetError());
    }

    // SDL3 sends no SDL_EVENT_TEXT_INPUT unless it is enabled for the window.
    // Without this, typing in the editor produced no events at all.
    SDL_StartTextInput(window_);

    if (const float scale = content_scale(); scale != 1.0F) {
        SDL_SetWindowSize(window_, scaled(width, scale), scaled(height, scale));
    }
}

Window::~Window() { destroy(); }

Window::Window(Window&& other) noexcept : window_(std::exchange(other.window_, nullptr)) {}

Window& Window::operator=(Window&& other) noexcept {
    if (this != &other) {
        destroy();
        window_ = std::exchange(other.window_, nullptr);
    }
    return *this;
}

void Window::destroy() noexcept {
    // Only the object that currently owns the handle releases the reference: after
    // a move the source has window_ == nullptr and must not count.
    if (window_ != nullptr) {
        SDL_StopTextInput(window_);
        SDL_DestroyWindow(window_);
        window_ = nullptr;
        release_video_subsystem();
    }
}

float Window::content_scale() const {
    // Where the system already works in units (Wayland), the density cancels it out.
    const float display = SDL_GetWindowDisplayScale(window_);
    const float density = SDL_GetWindowPixelDensity(window_);
    return display > 0.0F && density > 0.0F ? display / density : 1.0F;
}

void Window::size(int& width, int& height) const {
    SDL_GetWindowSize(window_, &width, &height);
    const float scale = content_scale();
    width = scaled(width, 1.0F / scale);
    height = scaled(height, 1.0F / scale);
}

void Window::place(int width, int height) {
    if (width <= 0 || height <= 0) {
        SDL_GetWindowSize(window_, &width, &height);
    } else {
        width = scaled(width, content_scale());
        height = scaled(height, content_scale());
    }
    SDL_Rect screen{};
    if (!SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window_), &screen)) {
        SDL_SetWindowSize(window_, width, height);
        return;
    }
    int top = 0;
    int left = 0;
    int bottom = 0;
    int right = 0;
    // Not every system tells; then the borders count as nothing.
    SDL_GetWindowBordersSize(window_, &top, &left, &bottom, &right);
    width = std::min(width, screen.w - left - right);
    height = std::min(height, screen.h - top - bottom);
    SDL_SetWindowSize(window_, width, height);
    // Centred with its borders: SDL's own centring leaves the title bar out.
    SDL_SetWindowPosition(window_, screen.x + left + (screen.w - left - right - width) / 2,
                          screen.y + top + (screen.h - top - bottom - height) / 2);
}

void Window::maximize() { SDL_MaximizeWindow(window_); }

void Window::set_text_input_area(int x, int y, int width, int height, int cursor) {
    const std::array<int, 5> wanted{x, y, width, height, cursor};
    if (wanted == text_area_) {
        return;
    }
    text_area_ = wanted;
    const float scale = content_scale();
    const SDL_Rect area{scaled(x, scale), scaled(y, scale), scaled(width, scale),
                        scaled(height, scale)};
    SDL_SetTextInputArea(window_, &area, scaled(cursor, scale));
}

void Window::show() { SDL_ShowWindow(window_); }

bool Window::poll_events(InputEvent& out_event) {
    SDL_Event sdl_event;
    if (!SDL_PollEvent(&sdl_event)) {
        return false;
    }

    out_event = translate_sdl_event(sdl_event);
    // Zero for the events without a pointer.
    const float scale = content_scale();
    out_event.mouse_x /= scale;
    out_event.mouse_y /= scale;
    return true;
}

}  // namespace vellum::platform
