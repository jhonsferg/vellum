// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Input events independent of SDL. */

#include <cstdint>
#include <string>

union SDL_Event;
/// @brief Kind of input event.

namespace vellum::platform {

/// @brief Kind of input event.
enum class InputEventType : uint8_t {
    None,
    Quit,
    KeyDown,
    KeyUp,
    TextInput,
    WindowResized,
    MouseWheel,
    MouseButtonDown,
    MouseButtonUp,
    MouseMove,
    FocusGained,
    ThemeChanged,  // the system switched between light and dark
    FileDropped,   // `text` is the path
};

/// @brief One input event; which fields are valid depends on `type`.
struct InputEvent {
    InputEventType type = InputEventType::None;  ///< Kind of event.

    /// KeyDown/KeyUp: raw SDL key code (SDL_Keycode), untranslated, so that this
    /// header does not depend on <SDL3/SDL_keycode.h>.
    int32_t key_code = 0;

    /// Modifiers held on KeyDown/KeyUp (ctrl also on MouseWheel).
    bool ctrl = false;
    bool shift = false;  ///< Shift is held.
    bool alt = false;    ///< Alt is held.

    /// TextInput: the entered UTF-8 text (a copy).
    std::string text;

    /// WindowResized.
    int32_t width = 0;
    int32_t height = 0;  ///< New window height.

    /// MouseWheel: vertical scroll (positive = up).
    float scroll_y = 0.0F;

    /// MouseButtonDown/Up/Move: coordinates in logical pixels.
    float mouse_x = 0.0F;
    float mouse_y = 0.0F;  ///< Pointer Y.

    /// MouseButtonDown/Up: button (1=left, 2=middle, 3=right).
    int32_t mouse_button = 0;
    int32_t clicks = 1;  ///< 2 double click, 3 triple
};

/// @brief Translates a native SDL_Event into an InputEvent.
///
/// Events that are not handled map to InputEventType::None.
InputEvent translate_sdl_event(const SDL_Event& sdl_event);

}  // namespace vellum::platform
