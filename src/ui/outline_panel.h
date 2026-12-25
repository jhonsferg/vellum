// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Side panel with outline and files. */

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

class SkCanvas;

namespace vellum::render {
struct Theme;
}

namespace vellum::ui {

/// @brief Left side panel with two views: heading outline and files.
class OutlinePanel {
   public:
    static constexpr float kWidth = 260.0F;  ///< Width of the panel.
    static constexpr float kHeader = 40.0F;  ///< Height of the header.
    /// @brief View shown by the panel.
    enum class Section { Outline, Files };  ///< View shown by the panel.
    /// @brief Icon of an entry.
    enum class Icon { None, Up, Folder, FolderOpen, File };  ///< Icon of an entry.
    /// @brief One row of the list.
    struct Entry {
        unsigned level = 1;      ///< 1 = no indentation
        std::string title;       ///< Text.
        Icon icon = Icon::None;  ///< Icon.
    };

    /// @brief `keep_position`: the list is the same view, only its content changed.
    void set_entries(std::vector<Entry> entries, bool keep_position = false);
    /// @brief Switches the view.
    void set_section(Section section) { section_ = section; }
    /// @brief Current view.
    [[nodiscard]] Section section() const { return section_; }
    /// @brief Header tab under the point.
    [[nodiscard]] std::optional<Section> section_at(float x, float y) const;
    void scroll(float delta);  ///< Scrolls the list.
    /// @brief Draws between `top` and `top + height`; `current` is highlighted and
    /// kept visible.
    void draw(SkCanvas* canvas, const render::Theme& theme, float top, float height,
              size_t current);
    /// @brief Entry under the point according to the last drawing, or -1.
    [[nodiscard]] int hit(float x, float y) const;
    bool hover(float x, float y);  ///< Highlights the entry under the point; true if it changed.

   private:
    std::vector<Entry> entries_;
    Section section_ = Section::Outline;
    float top_ = 0.0F;
    float height_ = 0.0F;
    float offset_ = 0.0F;
    size_t current_ = 0;
    int hover_ = -1;
};

}  // namespace vellum::ui
