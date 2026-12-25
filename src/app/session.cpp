// SPDX-License-Identifier: MIT
#include "app/session.h"

#include <cmath>
#include <sstream>
#include <toml++/toml.hpp>

namespace vellum::app {

std::string Session::serialize() const {
    toml::array list;
    for (const Tab& tab : tabs) {
        if (!tab.path.empty()) {
            list.push_back(toml::table{{"path", tab.path},
                                       {"block", static_cast<int64_t>(tab.block)},
                                       {"fraction", static_cast<double>(tab.fraction)}});
        }
    }
    const toml::table root{
        {"active_tab", static_cast<int64_t>(active)},
        {"window", toml::table{{"width", width}, {"height", height}, {"maximized", maximized}}},
        {"view", toml::table{{"zoom", static_cast<double>(zoom)},
                             {"outline", outline},
                             {"files_panel", files_panel},
                             {"split", split},
                             {"focus", focus},
                             {"typewriter", typewriter},
                             {"live_editing", live_editing}}},
        {"tabs", std::move(list)}};
    std::ostringstream out;
    out << root << '\n';
    return out.str();
}

Session Session::parse(std::string_view text) {
    Session session;
    toml::table root;
    try {
        root = toml::parse(text);
    } catch (const toml::parse_error&) {
        return session;
    }
    const auto window = root["window"];
    const int64_t w = window["width"].value_or<int64_t>(0);
    const int64_t h = window["height"].value_or<int64_t>(0);
    if (w >= 200 && h >= 150 && w <= 16384 && h <= 16384) {
        session.width = static_cast<int>(w);
        session.height = static_cast<int>(h);
    }
    session.maximized = window["maximized"].value_or(true);
    const auto view = root["view"];
    const double zoom = view["zoom"].value_or(1.0);
    if (zoom >= 0.5 && zoom <= 3.0) {
        session.zoom = static_cast<float>(zoom);
    }
    session.outline = view["outline"].value_or(false);
    session.files_panel = view["files_panel"].value_or(false);
    session.split = view["split"].value_or(false);
    session.focus = view["focus"].value_or(false);
    session.typewriter = view["typewriter"].value_or(false);
    session.live_editing = view["live_editing"].value_or(false);
    const int64_t active = root["active_tab"].value_or<int64_t>(0);
    session.active = active > 0 ? static_cast<size_t>(active) : 0;
    if (const toml::array* list = root["tabs"].as_array()) {
        for (const toml::node& node : *list) {
            const toml::table* entry = node.as_table();
            if (entry == nullptr || session.tabs.size() >= 100) {
                continue;
            }
            Tab tab;
            tab.path = (*entry)["path"].value_or(std::string());
            const int64_t block = (*entry)["block"].value_or<int64_t>(0);
            const double fraction = (*entry)["fraction"].value_or(0.0);
            if (!tab.path.empty() && block >= 0 && std::isfinite(fraction)) {
                tab.block = static_cast<size_t>(block);
                tab.fraction = static_cast<float>(fraction);
                session.tabs.push_back(std::move(tab));
            }
        }
    }
    return session;
}

}  // namespace vellum::app
