// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief SDL window with automatic lifetime. */

#include <array>
#include <cstdint>
#include <string_view>

#include "platform/input.h"

struct SDL_Window;

namespace vellum::platform {

/// @brief RAII wrapper of an SDL_Window.
///
/// Move-only: the native window has a single owner; the handle is never copied.
class Window {
   public:
    /// @brief Creates a resizable window; throws std::runtime_error on failure.
    ///
    /// On Windows it stays hidden until show(): the system paints a window as
    /// soon as it appears, before there is anything to put in it.
    Window(std::string_view title, int32_t width, int32_t height);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    Window(Window&& other) noexcept;             ///< Takes over the window of `other`.
    Window& operator=(Window&& other) noexcept;  ///< Takes over the window of `other`.

    /// @brief Native handle, used by render/gpu_context to create the Vulkan
    /// surface (SDL_Vulkan_CreateSurface). Ownership stays with this object.
    [[nodiscard]] SDL_Window* native_handle() const noexcept { return window_; }

    /// @brief Takes the next pending SDL event, translated to an InputEvent.
    /// @param[out] out_event Filled only if there was an event.
    /// @return false if the queue is empty.
    bool poll_events(InputEvent& out_event);

    /// @brief Pixels of the window for each unit of the interface: 1.5 with the screen
    /// at 150 %. Everything this class takes or gives is in interface units.
    [[nodiscard]] float content_scale() const;
    /// @brief Size of the window without borders.
    void size(int& width, int& height) const;

    /// @brief Gives the window a size, made to fit the screen, and centres it.
    /// @param width Wanted width, without borders; 0 keeps the current size.
    /// @param height Wanted height, without borders.
    void place(int width, int height);
    /// @brief Makes the window fill the screen, keeping its bars.
    void maximize();

    /// @brief Tells input methods where text is being written, so that they show
    /// their composition there.
    /// @param x Left of the line being edited, in window coordinates.
    /// @param y Top of that line.
    /// @param width Width of the line: the room the composition has.
    /// @param height Height of the line.
    /// @param cursor Distance from `x` to the text cursor.
    void set_text_input_area(int x, int y, int width, int height, int cursor);

    /// @brief Makes the window visible; call once the first frame is presented.
    void show();

   private:
    void destroy() noexcept;

    SDL_Window* window_ = nullptr;
    std::array<int, 5> text_area_{};  // the last one told to the system
};

}  // namespace vellum::platform
