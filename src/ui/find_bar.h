// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Find and replace bar. */

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

#include "ui/style.h"

class SkCanvas;

namespace vellum::render {
struct Theme;
}

namespace vellum::ui {

/// @brief Find and replace bar, floating at the top right of the document.
class FindBar {
   public:
    /// @brief Part of the bar under the pointer.
    enum class Part { Outside, Panel, Query, Replacement, Previous, Next, Close, One, All };

    void open(bool replace);  ///< Shows the bar.
    /// @brief Hides the bar.
    void close() {
        visible_ = false;
        focus_ = Part::Outside;
    }
    /// @brief Whether the bar is shown.
    [[nodiscard]] bool visible() const { return visible_; }
    /// @brief Whether the replacement field is shown.
    [[nodiscard]] bool replacing() const { return replace_; }
    /// @brief Whether a field has the keyboard.
    [[nodiscard]] bool focused() const { return visible_ && focus_ != Part::Outside; }
    void focus(Part field);  ///< Gives the keyboard to a field.
    /// @brief Returns the keyboard to the document.
    void unfocus() { focus_ = Part::Outside; }
    void switch_field();  ///< Moves the focus to the other field.

    /// @brief Edits the focused field. true if the search changed.
    bool type(std::string_view text);
    bool backspace();  ///< Deletes the last character; true if the search changed.
    /// @brief Sets the searched text.
    void set_query(std::string query) { query_ = std::move(query); }
    /// @brief Searched text.
    [[nodiscard]] const std::string& query() const { return query_; }
    /// @brief Replacement text.
    [[nodiscard]] const std::string& replacement() const { return replacement_; }

    /// @brief The field with the cursor in the last drawing.
    [[nodiscard]] const std::optional<TextSpot>& text_spot() const { return spot_; }
    /// @brief Window coordinates; `top` and `right` mark the corner of the document.
    void draw(SkCanvas* canvas, const render::Theme& theme, float right, float top, size_t current,
              size_t count);
    /// @brief According to the geometry of the last drawing.
    [[nodiscard]] Part hit(float x, float y) const;

   private:
    bool visible_ = false;
    bool replace_ = false;
    bool fresh_ = false;  // what is typed replaces the whole field
    Part focus_ = Part::Outside;
    std::string query_;
    std::string replacement_;
    float left_ = -1000.0F;
    float top_ = -1000.0F;
    std::optional<TextSpot> spot_;
};

}  // namespace vellum::ui
