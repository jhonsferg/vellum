// SPDX-License-Identifier: MIT
#include "render/emoji.h"

#include <unordered_map>

namespace vellum::render {

std::string with_emoji(std::string_view text) {
    static const std::unordered_map<std::string_view, std::string_view> kEmoji = {
        {"smile", "😄"},
        {"smiley", "😃"},
        {"grinning", "😀"},
        {"laughing", "😆"},
        {"joy", "😂"},
        {"wink", "😉"},
        {"blush", "😊"},
        {"heart_eyes", "😍"},
        {"thinking", "🤔"},
        {"sweat_smile", "😅"},
        {"cry", "😢"},
        {"sob", "😭"},
        {"angry", "😠"},
        {"sunglasses", "😎"},
        {"+1", "👍"},
        {"thumbsup", "👍"},
        {"-1", "👎"},
        {"thumbsdown", "👎"},
        {"clap", "👏"},
        {"wave", "👋"},
        {"pray", "🙏"},
        {"muscle", "💪"},
        {"eyes", "👀"},
        {"point_right", "👉"},
        {"point_left", "👈"},
        {"point_up", "☝️"},
        {"point_down", "👇"},
        {"ok_hand", "👌"},
        {"raised_hands", "🙌"},
        {"heart", "❤️"},
        {"broken_heart", "💔"},
        {"star", "⭐"},
        {"star2", "🌟"},
        {"sparkles", "✨"},
        {"fire", "🔥"},
        {"boom", "💥"},
        {"zap", "⚡"},
        {"rocket", "🚀"},
        {"tada", "🎉"},
        {"confetti_ball", "🎊"},
        {"trophy", "🏆"},
        {"medal_sports", "🏅"},
        {"gift", "🎁"},
        {"bulb", "💡"},
        {"memo", "📝"},
        {"pencil", "📝"},
        {"pencil2", "✏️"},
        {"book", "📖"},
        {"books", "📚"},
        {"bookmark", "🔖"},
        {"link", "🔗"},
        {"paperclip", "📎"},
        {"pushpin", "📌"},
        {"calendar", "📅"},
        {"clock1", "🕐"},
        {"hourglass", "⌛"},
        {"mag", "🔍"},
        {"lock", "🔒"},
        {"unlock", "🔓"},
        {"key", "🔑"},
        {"hammer", "🔨"},
        {"wrench", "🔧"},
        {"gear", "⚙️"},
        {"package", "📦"},
        {"computer", "💻"},
        {"keyboard", "⌨️"},
        {"desktop_computer", "🖥️"},
        {"floppy_disk", "💾"},
        {"file_folder", "📁"},
        {"open_file_folder", "📂"},
        {"page_facing_up", "📄"},
        {"chart_with_upwards_trend", "📈"},
        {"chart_with_downwards_trend", "📉"},
        {"bar_chart", "📊"},
        {"bug", "🐛"},
        {"beetle", "🐞"},
        {"construction", "🚧"},
        {"warning", "⚠️"},
        {"no_entry", "⛔"},
        {"x", "❌"},
        {"heavy_check_mark", "✔️"},
        {"white_check_mark", "✅"},
        {"ballot_box_with_check", "☑️"},
        {"question", "❓"},
        {"exclamation", "❗"},
        {"information_source", "ℹ️"},
        {"red_circle", "🔴"},
        {"green_circle", "🟢"},
        {"yellow_circle", "🟡"},
        {"blue_circle", "🔵"},
        {"arrow_right", "➡️"},
        {"arrow_left", "⬅️"},
        {"arrow_up", "⬆️"},
        {"arrow_down", "⬇️"},
        {"recycle", "♻️"},
        {"art", "🎨"},
        {"penguin", "🐧"},
        {"snake", "🐍"},
        {"crab", "🦀"},
        {"whale", "🐳"},
        {"coffee", "☕"},
        {"globe_with_meridians", "🌐"},
        {"earth_americas", "🌎"},
        {"sunny", "☀️"},
        {"moon", "🌙"},
        {"skull", "💀"},
        {"100", "💯"},
    };
    std::string out;
    size_t done = 0;
    for (size_t open = text.find(':'); open != std::string_view::npos;) {
        const size_t close = text.find(':', open + 1);
        if (close == std::string_view::npos) {
            break;
        }
        const auto found = kEmoji.find(text.substr(open + 1, close - open - 1));
        if (found == kEmoji.end()) {
            open = close;
            continue;
        }
        out.append(text.substr(done, open - done)).append(found->second);
        done = close + 1;
        open = text.find(':', done);
    }
    out.append(text.substr(done));
    return out;
}

}  // namespace vellum::render
