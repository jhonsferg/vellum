// SPDX-License-Identifier: MIT
#include "app/script.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <fstream>
#include <sstream>

#include "platform/clipboard.h"

namespace vellum::app {

namespace {

void mouse(Uint32 type, float x, float y, Uint8 button = SDL_BUTTON_LEFT, Uint8 clicks = 1) {
    SDL_Event event{};
    event.type = type;
    if (type == SDL_EVENT_MOUSE_MOTION) {
        event.motion.x = x;
        event.motion.y = y;
    } else {
        event.button.button = button;
        event.button.clicks = clicks;
        event.button.x = x;
        event.button.y = y;
    }
    SDL_PushEvent(&event);
}

}  // namespace

Script::Script(const std::string& path) {
    std::ifstream file(path);
    for (std::string line; std::getline(file, line);) {
        if (!line.empty() && line.front() != '#') {
            lines_.push_back(line);
        }
    }
}

void Script::step(const std::function<void(const std::string&, const std::string&)>& app) {
    std::istringstream line(lines_.front());
    lines_.pop_front();
    std::string command;
    line >> command;
    std::string rest;
    std::getline(line >> std::ws, rest);
    std::istringstream args(rest);
    float a = 0.0F;
    float b = 0.0F;
    float c = 0.0F;
    float d = 0.0F;
    args >> a >> b >> c >> d;

    if (command == "key") {
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        while (rest.starts_with("ctrl+") || rest.starts_with("shift+") ||
               rest.starts_with("alt+")) {
            if (rest.starts_with("alt+")) {
                event.key.mod |= SDL_KMOD_LALT;
                rest.erase(0, 4);
                continue;
            }
            const bool ctrl = rest.starts_with("ctrl+");
            event.key.mod |= ctrl ? SDL_KMOD_LCTRL : SDL_KMOD_LSHIFT;
            rest.erase(0, ctrl ? 5 : 6);
        }
        event.key.key = SDL_GetKeyFromName(rest.c_str());
        SDL_PushEvent(&event);
    } else if (command == "type") {
        texts_.push_back(rest);
        SDL_Event event{};
        event.type = SDL_EVENT_TEXT_INPUT;
        event.text.text = texts_.back().c_str();
        SDL_PushEvent(&event);
    } else if (command == "wheel") {
        SDL_Event event{};
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.y = a;
        event.wheel.mouse_x = 600.0F;
        event.wheel.mouse_y = 400.0F;
        SDL_PushEvent(&event);
    } else if (command == "move") {
        mouse(SDL_EVENT_MOUSE_MOTION, a, b);
    } else if (command == "click") {
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, a, b);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, a, b);
    } else if (command == "double-click" || command == "triple-click") {
        const Uint8 clicks = command == "double-click" ? 2 : 3;
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, a, b, SDL_BUTTON_LEFT, clicks);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, a, b, SDL_BUTTON_LEFT, clicks);
    } else if (command == "middle-click") {
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, a, b, SDL_BUTTON_MIDDLE);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, a, b, SDL_BUTTON_MIDDLE);
    } else if (command == "right-click") {
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, a, b, SDL_BUTTON_RIGHT);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, a, b, SDL_BUTTON_RIGHT);
    } else if (command == "drop") {
        // SDL does not copy the text: it must live until the event is processed.
        static std::string dropped;
        dropped = rest;
        SDL_Event event{};
        event.type = SDL_EVENT_DROP_FILE;
        event.drop.data = dropped.c_str();
        SDL_PushEvent(&event);
    } else if (command == "double-drag") {
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, a, b, SDL_BUTTON_LEFT, 2);
        mouse(SDL_EVENT_MOUSE_MOTION, c, d);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, c, d, SDL_BUTTON_LEFT, 2);
    } else if (command == "drag") {
        mouse(SDL_EVENT_MOUSE_BUTTON_DOWN, a, b);
        mouse(SDL_EVENT_MOUSE_MOTION, c, d);
        mouse(SDL_EVENT_MOUSE_BUTTON_UP, c, d);
    } else if (command == "save-clipboard") {
        saved_clipboard_ = platform::Clipboard::get_text();
    } else if (command == "restore-clipboard") {
        platform::Clipboard::set_text(saved_clipboard_);
    } else if (command == "echo-clipboard") {
        std::printf("clipboard: [%s]\n", platform::Clipboard::get_text().c_str());
    } else if (command == "quit") {
        SDL_Event event{};
        event.type = SDL_EVENT_QUIT;
        SDL_PushEvent(&event);
    } else {
        app(command, rest);
    }
}

}  // namespace vellum::app
