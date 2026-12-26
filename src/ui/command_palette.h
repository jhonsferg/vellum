// SPDX-License-Identifier: MIT
/** @file
 *  @brief Command palette: type and choose among commands, headings, tabs and
 *  recent files. */
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "ui/style.h"

class SkCanvas;

namespace vellum::render {
struct Theme;
}

namespace vellum::ui {

/// @brief Searchable list of commands.
class CommandPalette {
   public:
    /// @brief One option.
    struct Entry {
        std::string title;  ///< Text of the option.
        std::string hint;   ///< shortcut or kind
    };

    void open(std::vector<Entry> entries);  ///< Opens with a list of options.
    /// @brief Search mode: the caller provides the entries, without filtering.
    void open_search(std::string placeholder);
    void set_results(std::vector<Entry> entries);  ///< Replaces the results in search mode.
    /// @brief Sets the hint of the empty field.
    void set_placeholder(std::string placeholder) { placeholder_ = std::move(placeholder); }
    /// @brief Typed text.
    [[nodiscard]] const std::string& query() const { return query_; }
    /// @brief Closes the palette.
    void close() { visible_ = false; }
    /// @brief Whether it is open.
    [[nodiscard]] bool visible() const { return visible_; }
    /// @brief Whether it is still appearing.
    [[nodiscard]] bool animating() const { return visible_ && fade_.running(); }

    void type(std::string_view text);  ///< Appends typed text.
    void backspace();                  ///< Removes the last character.
    void move(int step);               ///< Moves the highlight.
    /// @brief Index (in the list given to open()) of the highlighted option.
    [[nodiscard]] std::optional<size_t> selected() const;

    /// @brief The field with the cursor in the last drawing.
    [[nodiscard]] const std::optional<TextSpot>& text_spot() const { return spot_; }
    /// @brief Draws the palette.
    void draw(SkCanvas* canvas, float width, float height, const render::Theme& theme);
    /// @brief Option under the point, according to the last drawing.
    [[nodiscard]] std::optional<size_t> hit(float x, float y) const;
    /// @brief Whether the point is inside it.
    [[nodiscard]] bool contains(float x, float y) const { return box_.contains(x, y); }
    bool hover(float x, float y);  ///< Highlights the option under the point; true if it changed.

    /// @brief How well `title` matches the typed text (higher is better); nothing
    /// if it does not match. Case and accents are ignored.
    [[nodiscard]] static std::optional<int> score(std::string_view title, std::string_view query);

   private:
    void filter();

    bool visible_ = false;
    std::vector<Entry> entries_;
    std::string query_;
    bool search_ = false;
    std::string placeholder_;
    std::vector<size_t> matches_;
    size_t current_ = 0;
    size_t first_ = 0;  // first visible row
    SkRect box_ = SkRect::MakeEmpty();
    Fade fade_;
    std::optional<TextSpot> spot_;
};

}  // namespace vellum::ui
