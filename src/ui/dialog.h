// SPDX-License-Identifier: MIT
/** @file
 *  @brief Modal dialog drawn inside the window: notices and questions. */
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "include/core/SkRect.h"
#include "platform/input.h"
#include "ui/style.h"

namespace skia::textlayout {
class Paragraph;
}

namespace vellum::ui {

/// @brief Veil over the window and buttons shared by all dialogs.
void scrim(SkCanvas* canvas, float width, float height);
/// @brief Draws one button.
void button(SkCanvas* canvas, const render::Theme& theme, const SkRect& box, std::string_view label,
            bool primary, bool focused, bool hovered);
[[nodiscard]] float button_width(std::string_view label);  ///< Width of a button with that label.

/// @brief Message with buttons.
class MessageDialog {
   public:
    /// @brief One button.
    struct Button {
        int id;             ///< Value returned when chosen.
        std::string label;  ///< Text.
    };

    /// @brief `cancel` is what Escape answers; the focus starts on `preferred`.
    MessageDialog(const render::Theme& theme, std::string title, const std::string& message,
                  std::vector<Button> buttons, int cancel, int preferred);
    ~MessageDialog();
    MessageDialog(MessageDialog&&) noexcept;             ///< Moves the dialog.
    MessageDialog& operator=(MessageDialog&&) noexcept;  ///< Moves the dialog.

    /// @brief The chosen id, once there is one.
    [[nodiscard]] std::optional<int> handle(const platform::InputEvent& event, float width,
                                            float height);
    /// @brief Draws the dialog.
    void draw(SkCanvas* canvas, float width, float height, const render::Theme& theme) const;
    /// @brief Whether it is still appearing.
    [[nodiscard]] bool animating() const { return fade_.running(); }
    /// @brief Rectangle of a button.
    [[nodiscard]] SkRect button_rect(size_t index, float width, float height) const;

   private:
    [[nodiscard]] SkRect box(float width, float height) const;
    [[nodiscard]] std::optional<size_t> button_at(float x, float y, float width,
                                                  float height) const;

    std::string title_;
    std::unique_ptr<skia::textlayout::Paragraph> body_;
    std::vector<Button> buttons_;
    int cancel_;
    size_t focus_ = 0;
    std::optional<size_t> hover_;
    Fade fade_;
};

}  // namespace vellum::ui
