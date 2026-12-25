// SPDX-License-Identifier: MIT
#include "ui/dialog.h"

#include <SDL3/SDL_keycode.h>

#include <algorithm>

#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "render/fonts.h"
#include "render/theme.h"

namespace vellum::ui {

namespace textlayout = skia::textlayout;

namespace {

constexpr float kWidth = 460.0F;
constexpr float kPad = 22.0F;
constexpr float kTitle = 26.0F;
constexpr float kButton = 32.0F;
constexpr float kGap = 8.0F;

}  // namespace

void scrim(SkCanvas* canvas, float width, float height) {
    canvas->drawRect(SkRect::MakeWH(width, height), fill(SkColorSetARGB(0x80, 0, 0, 0)));
}

float button_width(std::string_view label) {
    return std::max(text_width(render::ui_font(13.0F, true), label) + 32.0F, 92.0F);
}

void button(SkCanvas* canvas, const render::Theme& theme, const SkRect& box, std::string_view label,
            bool primary, bool focused, bool hovered) {
    if (primary) {
        highlight(canvas, box, theme.chrome_accent_color);
    } else {
        highlight(canvas, box, theme.popup_border_color);
    }
    if (hovered) {
        highlight(canvas, box, theme.hover_color);
    }
    if (focused) {
        SkPaint ring = stroke(theme.chrome_accent_color, 2.0F);
        ring.setAntiAlias(true);
        canvas->drawRoundRect(box.makeOutset(3.0F, 3.0F), kItemRadius + 3.0F, kItemRadius + 3.0F,
                              ring);
    }
    const SkFont font = render::ui_font(13.0F, primary);
    text(canvas, label, box.centerX() - (text_width(font, label) / 2.0F),
         centered_baseline(font, box.centerY()), font,
         primary ? theme.background_color : theme.heading_color);
}

MessageDialog::MessageDialog(const render::Theme& theme, std::string title,
                             const std::string& message, std::vector<Button> buttons, int cancel,
                             int preferred)
    : title_(std::move(title)), buttons_(std::move(buttons)), cancel_(cancel) {
    textlayout::TextStyle style;
    style.setColor(theme.text_color);
    style.setFontFamilies({SkString(render::preferred_sans().c_str())});
    style.setFontSize(13.5F);
    style.setHeight(1.5F);
    style.setHeightOverride(true);
    textlayout::ParagraphStyle paragraph;
    paragraph.setTextStyle(style);
    paragraph.setMaxLines(24);
    paragraph.setEllipsis(SkString("\xE2\x80\xA6"));
    auto builder = textlayout::ParagraphBuilder::make(paragraph, render::shared_font_collection(),
                                                      render::shared_unicode());
    builder->addText(message.data(), message.size());
    body_ = builder->Build();
    body_->layout(kWidth - (2.0F * kPad));
    for (size_t i = 0; i < buttons_.size(); ++i) {
        if (buttons_[i].id == preferred) {
            focus_ = i;
        }
    }
    fade_.start();
}

MessageDialog::~MessageDialog() = default;
MessageDialog::MessageDialog(MessageDialog&&) noexcept = default;
MessageDialog& MessageDialog::operator=(MessageDialog&&) noexcept = default;

SkRect MessageDialog::box(float width, float height) const {
    // With many long buttons the panel widens.
    float row = 2.0F * kPad;
    for (const Button& entry : buttons_) {
        row += button_width(entry.label) + kGap;
    }
    const float wide = std::max(kWidth, row);
    const float tall = kPad + kTitle + 8.0F + body_->getHeight() + kPad + kButton + kPad;
    return SkRect::MakeXYWH(std::max((width - wide) / 2.0F, 0.0F),
                            std::max((height - tall) / 2.0F, 0.0F), wide, tall);
}

// In a row, on the right, in the order received.
SkRect MessageDialog::button_rect(size_t index, float width, float height) const {
    const SkRect panel_box = box(width, height);
    float right = panel_box.right() - kPad;
    for (size_t i = buttons_.size(); i-- > index + 1;) {
        right -= button_width(buttons_[i].label) + kGap;
    }
    const float wide = button_width(buttons_[index].label);
    return SkRect::MakeXYWH(right - wide, panel_box.bottom() - kPad - kButton, wide, kButton);
}

std::optional<size_t> MessageDialog::button_at(float x, float y, float width, float height) const {
    for (size_t i = 0; i < buttons_.size(); ++i) {
        if (button_rect(i, width, height).contains(x, y)) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<int> MessageDialog::handle(const platform::InputEvent& event, float width,
                                         float height) {
    using platform::InputEventType;
    switch (event.type) {
        case InputEventType::KeyDown: {
            const auto key = static_cast<SDL_Keycode>(event.key_code);
            const size_t count = buttons_.size();
            if (key == SDLK_ESCAPE) {
                return cancel_;
            }
            if (key == SDLK_RETURN || key == SDLK_KP_ENTER || key == SDLK_SPACE) {
                return buttons_[focus_].id;
            }
            if (key == SDLK_RIGHT || (key == SDLK_TAB && !event.shift)) {
                focus_ = (focus_ + 1) % count;
            } else if (key == SDLK_LEFT || key == SDLK_TAB) {
                focus_ = (focus_ + count - 1) % count;
            }
            break;
        }
        case InputEventType::MouseMove:
            hover_ = button_at(event.mouse_x, event.mouse_y, width, height);
            break;
        case InputEventType::MouseButtonDown:
            if (event.mouse_button == 1) {
                if (const auto at = button_at(event.mouse_x, event.mouse_y, width, height)) {
                    return buttons_[*at].id;
                }
            }
            break;
        default:
            break;
    }
    return std::nullopt;
}

void MessageDialog::draw(SkCanvas* canvas, float width, float height,
                         const render::Theme& theme) const {
    scrim(canvas, width, height);
    const SkRect panel_box = box(width, height);
    begin_fade(canvas, panel_box, fade_);
    panel(canvas, panel_box, theme);
    const SkFont font = render::ui_font(16.0F, true);
    text(canvas, title_, panel_box.left() + kPad,
         centered_baseline(font, panel_box.top() + kPad + (kTitle / 2.0F)), font,
         theme.heading_color);
    body_->paint(canvas, panel_box.left() + kPad, panel_box.top() + kPad + kTitle + 8.0F);
    for (size_t i = 0; i < buttons_.size(); ++i) {
        const bool primary = buttons_[i].id != cancel_ && i + 1 == buttons_.size();
        button(canvas, theme, button_rect(i, width, height), buttons_[i].label, primary,
               i == focus_, hover_ == i);
    }
    canvas->restore();
}

}  // namespace vellum::ui
