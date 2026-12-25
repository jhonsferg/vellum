// SPDX-License-Identifier: MIT
#include "platform/clipboard.h"

#include <SDL3/SDL.h>

#include "platform/sdl_ptr.h"

namespace vellum::platform {

void Clipboard::set_text(std::string_view text) {
    // SDL_SetClipboardText needs a NUL-terminated string.
    SDL_SetClipboardText(std::string(text).c_str());
}

std::string Clipboard::get_text() {
    const SdlPtr<char> text(SDL_GetClipboardText());
    return text == nullptr ? std::string() : std::string(text.get());
}

}  // namespace vellum::platform
