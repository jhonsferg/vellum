// SPDX-License-Identifier: MIT
#include "app/session.h"

#include <cmath>
#include <sstream>

namespace vellum::app {

std::string Session::serialize() const {
    std::ostringstream out;
    out << "window " << width << ' ' << height << '\n';
    out << "maximized " << (maximized ? 1 : 0) << '\n';
    out << "zoom " << zoom << '\n';
    out << "active " << active << '\n';
    out << "outline " << (outline ? 1 : 0) << '\n';
    out << "files " << (files_panel ? 1 : 0) << '\n';
    out << "split " << (split ? 1 : 0) << '\n';
    out << "focus " << (focus ? 1 : 0) << '\n';
    out << "typewriter " << (typewriter ? 1 : 0) << '\n';
    out << "live " << (live_editing ? 1 : 0) << '\n';
    for (const Tab& tab : tabs) {
        if (!tab.path.empty() && tab.path.find('\n') == std::string::npos) {
            out << "tab " << tab.block << ' ' << tab.fraction << ' ' << tab.path << '\n';
        }
    }
    return out.str();
}

Session Session::parse(std::string_view text) {
    Session session;
    std::istringstream lines{std::string(text)};
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string key;
        words >> key;
        if (key == "window") {
            int w = 0;
            int h = 0;
            if (words >> w >> h && w >= 200 && h >= 150 && w <= 16384 && h <= 16384) {
                session.width = w;
                session.height = h;
            }
        } else if (key == "maximized") {
            int on = 1;
            session.maximized = !(words >> on && on == 0);
        } else if (key == "zoom") {
            float zoom = 0.0F;
            if (words >> zoom && zoom >= 0.5F && zoom <= 3.0F) {
                session.zoom = zoom;
            }
        } else if (key == "outline") {
            int shown = 0;
            session.outline = words >> shown && shown == 1;
        } else if (key == "split") {
            int shown = 0;
            session.split = words >> shown && shown == 1;
        } else if (key == "focus") {
            int on = 0;
            session.focus = words >> on && on == 1;
        } else if (key == "live") {
            int on = 0;
            session.live_editing = words >> on && on == 1;
        } else if (key == "typewriter") {
            int on = 0;
            session.typewriter = words >> on && on == 1;
        } else if (key == "files") {
            int shown = 0;
            session.files_panel = words >> shown && shown == 1;
        } else if (key == "active") {
            words >> session.active;
        } else if (key == "tab" && session.tabs.size() < 100) {
            Tab tab;
            words >> tab.block >> tab.fraction;
            if (words && words.get() == ' ' && std::getline(words, tab.path) && !tab.path.empty() &&
                std::isfinite(tab.fraction)) {
                session.tabs.push_back(std::move(tab));
            }
        }
    }
    return session;
}

}  // namespace vellum::app
