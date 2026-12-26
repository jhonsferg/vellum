// SPDX-License-Identifier: MIT
/** @file
 *  @brief Built-in file chooser: open, save and export without external
 *  programs. */
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "include/core/SkRect.h"
#include "platform/input.h"
#include "ui/style.h"

namespace vellum::ui {

/// @brief File chooser.
class FileDialog {
   public:
    /// @brief What the chooser is for.
    enum class Mode { Open, Save };  ///< What the chooser is for.
    /// @brief A file or folder of the list.
    struct Entry {
        std::string name;     ///< Name.
        bool folder = false;  ///< Whether it is a folder.
    };

    /// @brief `extensions` (".md") filters the files; empty shows all. `name` is the
    /// name proposed when saving.
    FileDialog(Mode mode, std::string title, const std::filesystem::path& folder, std::string name,
               std::vector<std::string> extensions);

    /// @brief The chosen path, or "" on cancel.
    [[nodiscard]] std::optional<std::string> handle(const platform::InputEvent& event, float width,
                                                    float height);
    /// @brief The field with the cursor in the last drawing.
    [[nodiscard]] const std::optional<TextSpot>& text_spot() const { return spot_; }
    /// @brief Draws the chooser.
    void draw(SkCanvas* canvas, float width, float height, const render::Theme& theme) const;
    /// @brief Whether it is still appearing.
    [[nodiscard]] bool animating() const { return fade_.running(); }

    /// @brief Folder shown; empty while the drives are listed (Windows).
    [[nodiscard]] const std::filesystem::path& folder() const { return folder_; }
    /// @brief Entries shown.
    [[nodiscard]] const std::vector<Entry>& entries() const { return shown_; }
    /// @brief Content of the text field.
    [[nodiscard]] const std::string& text_field() const { return field_; }
    /// @brief Whether it is waiting for confirmation to replace a file.
    [[nodiscard]] bool confirming() const { return !confirm_.empty(); }

   private:
    enum class Part { None, Up, All, Cancel, Accept, Row };
    struct Layout {
        SkRect box, up, path, list, field, all, cancel, accept;
    };

    [[nodiscard]] Layout layout(float width, float height) const;
    void list_folder();
    void filter();
    void go(const std::filesystem::path& folder);
    void up();
    void show(const std::filesystem::path& folder, const std::string& selected);
    void select(int index);
    void reveal();
    [[nodiscard]] std::optional<std::string> accept();
    [[nodiscard]] const char* accept_label() const;

    Mode mode_;
    std::string title_;
    std::filesystem::path folder_;
    std::string field_;
    std::vector<std::string> extensions_;
    bool all_files_ = false;
    std::vector<Entry> found_;  // everything in the folder
    std::vector<Entry> shown_;  // what passes the filter
    int selected_ = -1;
    float scroll_ = 0.0F;
    float list_height_ = 0.0F;
    std::string confirm_;                   // file to be replaced
    mutable std::optional<TextSpot> spot_;  // noted while drawing
    Part hover_ = Part::None;
    int hover_row_ = -1;
    Fade fade_;
};

}  // namespace vellum::ui
