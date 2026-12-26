// SPDX-License-Identifier: MIT
#include "ui/command_palette.h"

#include <algorithm>
#include <utility>

#include "i18n/i18n.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "render/fonts.h"
#include "render/theme.h"

namespace vellum::ui {

namespace {

constexpr float kWidth = 580.0F;
constexpr float kTop = 74.0F;
constexpr float kField = 46.0F;
constexpr float kRow = 34.0F;
constexpr size_t kRows = 9;

// Lower case and without Spanish accents.
std::string folded(std::string_view text) {
    std::string out;
    out.reserve(text.size());
    for (size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c == 0xC3 && i + 1 < text.size()) {
            const auto next = static_cast<unsigned char>(text[i + 1]) | 0x20U;
            const char plain = next == 0xA1                   ? 'a'
                               : next == 0xA9                 ? 'e'
                               : next == 0xAD                 ? 'i'
                               : next == 0xB3                 ? 'o'
                               : next == 0xBA || next == 0xBC ? 'u'
                                                              : '\0';
            if (plain != '\0') {
                out += plain;
                ++i;
                continue;
            }
        }
        out += c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : static_cast<char>(c);
    }
    return out;
}

}  // namespace

std::optional<int> CommandPalette::score(std::string_view title, std::string_view query) {
    const std::string text = folded(title);
    const std::string wanted = folded(query);
    if (wanted.empty()) {
        return 0;
    }
    // Contiguous at the start of a word, contiguous, or scattered letters.
    const size_t at = text.find(wanted);
    if (at != std::string::npos) {
        const bool word = at == 0 || text[at - 1] == ' ';
        return (word ? 3000 : 2000) - static_cast<int>(std::min<size_t>(at, 999));
    }
    size_t found = 0;
    size_t first = 0;
    size_t last = 0;
    for (size_t i = 0; i < text.size() && found < wanted.size(); ++i) {
        if (text[i] == wanted[found]) {
            first = found == 0 ? i : first;
            last = i;
            ++found;
        }
    }
    if (found < wanted.size()) {
        return std::nullopt;
    }
    return 1000 - static_cast<int>(std::min<size_t>(last - first, 999));
}

void CommandPalette::open(std::vector<Entry> entries) {
    entries_ = std::move(entries);
    query_.clear();
    search_ = false;
    placeholder_ = tr("Escribe una orden, un título o un archivo…");
    visible_ = true;
    fade_.start();
    filter();
}

void CommandPalette::open_search(std::string placeholder) {
    open({});
    search_ = true;
    placeholder_ = std::move(placeholder);
}

void CommandPalette::set_results(std::vector<Entry> entries) {
    entries_ = std::move(entries);
    filter();
}

void CommandPalette::filter() {
    std::vector<std::pair<int, size_t>> found;
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (const auto value = search_ ? std::optional<int>(0) : score(entries_[i].title, query_)) {
            found.emplace_back(*value, i);
        }
    }
    std::ranges::stable_sort(found, [](const auto& a, const auto& b) { return a.first > b.first; });
    matches_.clear();
    for (const auto& [value, index] : found) {
        matches_.push_back(index);
    }
    current_ = 0;
    first_ = 0;
}

void CommandPalette::type(std::string_view text) {
    for (const char c : text) {
        if (c != '\n' && c != '\r' && query_.size() < 100) {
            query_ += c;
        }
    }
    filter();
}

void CommandPalette::backspace() {
    while (!query_.empty() && (static_cast<unsigned char>(query_.back()) & 0xC0U) == 0x80U) {
        query_.pop_back();
    }
    if (!query_.empty()) {
        query_.pop_back();
    }
    filter();
}

void CommandPalette::move(int step) {
    if (matches_.empty()) {
        return;
    }
    const auto count = static_cast<long>(matches_.size());
    current_ = static_cast<size_t>(((static_cast<long>(current_) + step) % count + count) % count);
    first_ = std::min(first_, current_);
    if (current_ >= first_ + kRows) {
        first_ = current_ - kRows + 1;
    }
}

std::optional<size_t> CommandPalette::selected() const {
    return current_ < matches_.size() ? std::optional<size_t>(matches_[current_]) : std::nullopt;
}

void CommandPalette::draw(SkCanvas* canvas, float width, float height, const render::Theme& theme) {
    if (!visible_) {
        return;
    }
    const float wide = std::min(kWidth, width - 32.0F);
    const size_t rows = std::min(kRows, matches_.size() - std::min(first_, matches_.size()));
    const float tall =
        kField + 8.0F + (kRow * static_cast<float>(std::max<size_t>(rows, 1))) + 8.0F;
    box_ = SkRect::MakeXYWH((width - wide) / 2.0F, kTop, wide, tall);

    // Dim the rest so that attention stays here.
    canvas->drawRect(SkRect::MakeWH(width, height), fill(theme.shadow_color));
    begin_fade(canvas, box_, fade_);
    panel(canvas, box_, theme, 12.0F);

    const SkFont input = render::ui_font(15.0F);
    const float middle = box_.top() + (kField / 2.0F);
    const float x = box_.left() + 18.0F;
    text(canvas, query_.empty() ? std::string_view(placeholder_) : std::string_view(query_), x,
         centered_baseline(input, middle), input,
         query_.empty() ? theme.muted_text_color : theme.heading_color);
    const float caret = x + (query_.empty() ? -3.0F : text_width(input, query_) + 1.0F);
    canvas->drawRect(SkRect::MakeXYWH(caret, middle - 9.0F, 1.5F, 18.0F),
                     fill(theme.chrome_accent_color));
    spot_ =
        TextSpot{SkRect::MakeXYWH(box_.left(), middle - 9.0F, wide, 18.0F), caret - box_.left()};
    canvas->drawRect(SkRect::MakeXYWH(box_.left() + 1.0F, box_.top() + kField, wide - 2.0F, 1.0F),
                     fill(theme.popup_border_color));

    const SkFont font = render::ui_font(13.0F);
    const SkFont small = render::ui_font(11.5F);
    float top = box_.top() + kField + 8.0F;
    if (matches_.empty()) {
        text(
            canvas,
            search_ && query_.size() < 2 ? tr("Escribe al menos dos letras") : tr("Sin resultados"),
            x, centered_baseline(font, top + (kRow / 2.0F)), font, theme.muted_text_color);
    }
    for (size_t i = first_; i < first_ + rows; ++i) {
        const Entry& entry = entries_[matches_[i]];
        const bool here = i == current_;
        if (here) {
            highlight(canvas, SkRect::MakeXYWH(box_.left() + 8.0F, top, wide - 16.0F, kRow),
                      theme.hover_color);
        }
        const float line = top + (kRow / 2.0F);
        const float hint = text_width(small, entry.hint);
        canvas->save();
        canvas->clipRect(SkRect::MakeLTRB(x, top, box_.right() - hint - 34.0F, top + kRow));
        text(canvas, entry.title, x, centered_baseline(font, line), font,
             here ? theme.heading_color : theme.text_color);
        canvas->restore();
        text(canvas, entry.hint, box_.right() - 18.0F - hint, centered_baseline(small, line), small,
             theme.muted_text_color);
        top += kRow;
    }
    canvas->restore();
}

std::optional<size_t> CommandPalette::hit(float x, float y) const {
    const float local = y - (box_.top() + kField + 8.0F);
    if (!visible_ || !box_.contains(x, y) || local < 0.0F) {
        return std::nullopt;
    }
    const size_t row = first_ + static_cast<size_t>(local / kRow);
    return row < matches_.size() && row < first_ + kRows ? std::optional<size_t>(matches_[row])
                                                         : std::nullopt;
}

bool CommandPalette::hover(float x, float y) {
    const std::optional<size_t> under = hit(x, y);
    if (!under) {
        return false;
    }
    const auto found = std::ranges::find(matches_, *under);
    const auto row = static_cast<size_t>(found - matches_.begin());
    const bool changed = row != current_;
    current_ = row;
    return changed;
}

}  // namespace vellum::ui
