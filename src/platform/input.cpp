// SPDX-License-Identifier: MIT
#include "platform/input.h"

#include <SDL3/SDL.h>

namespace vellum::platform {

InputEvent translate_sdl_event(const SDL_Event& sdl_event) {
    InputEvent event;

    switch (sdl_event.type) {
        case SDL_EVENT_QUIT:
            event.type = InputEventType::Quit;
            break;

        case SDL_EVENT_KEY_DOWN:
            event.type = InputEventType::KeyDown;
            event.key_code = static_cast<int32_t>(sdl_event.key.key);
            event.ctrl = (sdl_event.key.mod & SDL_KMOD_CTRL) != 0;
            event.shift = (sdl_event.key.mod & SDL_KMOD_SHIFT) != 0;
            event.alt = (sdl_event.key.mod & SDL_KMOD_ALT) != 0;
            break;

        case SDL_EVENT_KEY_UP:
            event.type = InputEventType::KeyUp;
            event.key_code = static_cast<int32_t>(sdl_event.key.key);
            break;

        case SDL_EVENT_TEXT_INPUT: {
            event.type = InputEventType::TextInput;
            event.text = sdl_event.text.text;
            break;
        }

        case SDL_EVENT_WINDOW_RESIZED:
            event.type = InputEventType::WindowResized;
            event.width = sdl_event.window.data1;
            event.height = sdl_event.window.data2;
            break;

        case SDL_EVENT_SYSTEM_THEME_CHANGED:
            event.type = InputEventType::ThemeChanged;
            break;

        case SDL_EVENT_DROP_FILE:
            event.type = InputEventType::FileDropped;
            event.text = sdl_event.drop.data != nullptr ? sdl_event.drop.data : "";
            break;

        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            event.type = InputEventType::FocusGained;
            break;

        case SDL_EVENT_MOUSE_WHEEL:
            event.type = InputEventType::MouseWheel;
            // wheel.y is the scroll delta (ticks); wheel.mouse_y is the pointer position
            // at that moment. Do not mix them up: using mouse_y here produced a huge
            // scroll offset, so scrolling seemed not to work.
            event.scroll_y = sdl_event.wheel.y;
            event.mouse_x = sdl_event.wheel.mouse_x;
            event.mouse_y = sdl_event.wheel.mouse_y;
            event.ctrl = (SDL_GetModState() & SDL_KMOD_CTRL) != 0;
            break;

        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            event.type = InputEventType::MouseButtonDown;
            event.mouse_x = sdl_event.button.x;
            event.mouse_y = sdl_event.button.y;
            event.mouse_button = static_cast<int32_t>(sdl_event.button.button);
            event.clicks = sdl_event.button.clicks > 0 ? sdl_event.button.clicks : 1;
            break;

        case SDL_EVENT_MOUSE_BUTTON_UP:
            event.type = InputEventType::MouseButtonUp;
            event.mouse_x = sdl_event.button.x;
            event.mouse_y = sdl_event.button.y;
            event.mouse_button = static_cast<int32_t>(sdl_event.button.button);
            break;

        case SDL_EVENT_MOUSE_MOTION:
            event.type = InputEventType::MouseMove;
            event.mouse_x = sdl_event.motion.x;
            event.mouse_y = sdl_event.motion.y;
            break;

        default:
            event.type = InputEventType::None;
            break;
    }

    return event;
}

}  // namespace vellum::platform
