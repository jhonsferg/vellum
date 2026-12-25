// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Menu bar and drop-down menus. */

#include <functional>
#include <string>
#include <vector>

#include "ui/style.h"
#include "ui/view_mode.h"

class SkCanvas;

namespace vellum::render {
struct Theme;
}
struct SkRect;

namespace vellum::ui {

/// @brief Callbacks of the menu.
struct MenuCallbacks {
    std::function<void()> on_new;                       ///< New document.
    std::function<void()> on_open;                      ///< Open a file.
    std::function<void()> on_save;                      ///< Save.
    std::function<void()> on_save_as;                   ///< Save under another name.
    std::function<void()> on_quit;                      ///< Quit.
    std::function<void()> on_undo;                      ///< Undo.
    std::function<void()> on_redo;                      ///< Redo.
    std::function<void()> on_cut;                       ///< Cut.
    std::function<void()> on_copy;                      ///< Copy.
    std::function<void()> on_paste;                     ///< Paste.
    std::function<void()> on_toggle_view;               ///< Switch preview and editor.
    std::function<void()> on_toggle_remote_images;      ///< Allow or block remote images.
    std::function<void(int)> on_zoom;                   ///< +1 zoom in, -1 zoom out, 0 normal
    std::function<void()> on_about;                     ///< About box.
    std::function<void(bool replace)> on_find;          ///< Open the find bar.
    std::function<void()> on_outline;                   ///< Show the outline.
    std::function<void()> on_theme;                     ///< Change the theme.
    std::function<void()> on_config;                    ///< Open the settings file.
    std::function<void(const std::string&)> on_export;  ///< Export to the given format.
    std::function<void()> on_print;                     ///< Print.
    std::function<void()> on_palette;                   ///< Open the command palette.
    std::function<void()> on_reading_mode;              ///< Reading mode.
    std::function<void()> on_files;                     ///< Show the files panel.
    std::function<void(int)> on_format;                 ///< CustomMenu::Format
    std::function<void(int)> on_command;         ///< CustomMenu::Command::id for everything else
    std::function<void()> on_clear_recent;       ///< Empty the recent files.
    std::function<void()> on_toggle_serif;       ///< Switch the serif font.
    std::function<void(int)> on_navigate;        ///< Go back or forward.
    std::function<void(size_t)> on_open_recent;  ///< Open a recent file.
};

/// @brief Menu drawn with Skia inside the window.
///
/// Each menu is a drop-down of the menu bar and closes when it loses focus.
class CustomMenu {
   public:
    /// @brief One menu item.
    struct Item {
        std::string label;                ///< Text of the item.
        std::string shortcut;             ///< e.g. "Ctrl+S"
        int id = -1;                      ///< Command identifier.
        bool enabled = true;              ///< Whether it can be chosen.
        bool separator = false;           ///< Whether it is a separator line.
        std::vector<Item> children = {};  ///< side submenu
        bool checkable = false;           ///< option that is switched on and off
        bool checked = false;             ///< Whether it shows a check mark.
    };

    /// @brief One drop-down menu (File, Edit, etc.).
    struct Submenu {
        std::string title;        ///< Title in the menu bar.
        std::vector<Item> items;  ///< Items, top to bottom.
    };

    CustomMenu() = default;

    /// @brief Builds the default menus of vellum.
    void build_default_menu();
    void translate_menus();                  ///< Translates every label.
    std::vector<std::string> dictionaries_;  ///< Names shown in the spelling menu.

    /// @brief Sets the callbacks.
    void set_callbacks(MenuCallbacks cb);

    /// @brief Draws the menu bar only (no drop-down).
    void draw_menubar(SkCanvas* canvas, float width, const render::Theme& theme,
                      ViewMode mode) const;

    /// @brief Draws the open drop-down only, if there is one.
    void draw_dropdown(SkCanvas* canvas, float width, const render::Theme& theme) const;

    /// @brief Handles a click. Returns true if it was consumed.
    bool handle_click(float x, float y, float window_width);

    /// @brief Closes the open drop-down.
    void close_dropdown();

    /// @brief Whether a menu is open.
    [[nodiscard]] bool is_open() const noexcept { return active_dropdown_ >= 0; }
    /// @brief Whether a menu is still appearing.
    [[nodiscard]] bool animating() const { return is_open() && fade_.running(); }

    /// @brief Updates the highlight; moving over another title opens its menu.
    /// @return true if something changed.
    bool handle_mouse_move(float x, float y);

    /// @brief Arrows, Enter and Escape while a menu is open.
    enum class Key { Up, Down, Left, Right, Activate, Close };
    void handle_key(Key key);  ///< Applies a key to the open menu.

    /// @brief Commands the application receives through on_command (and their mark
    /// or state).
    enum Id : int {
        kToggleView = 20,
        kRemoteImages = 21,
        kOutline = 25,
        kReading = 32,
        kFiles = 33,
        kSerif = 35,
        kSelectAll = 15,
        kThemeSystem = 50,
        kThemeLight = 51,
        kThemeDark = 52,
        kNextTab = 53,
        kPreviousTab = 54,
        kNextHeading = 55,
        kPreviousHeading = 56,
        kGoToHeading = 57,
        kShortcuts = 58,
        kInsertImage = 70,
        kInsertTable = 71,
        kInsertCode = 72,
        kInsertFormula = 73,
        kInsertDiagram = 74,
        kSplit = 36,
        kAutosave = 8,
        kLangEs = 90,
        kLangEn = 91,
        kLangSystem = 92,
        kSpellOff = 18,
        kSpellFirst = 1000,  // + position in the dictionary list
        kCopyHtml = 16,
        kFolderSearch = 17,
        kFocus = 37,
        kTypewriter = 38,
        kLive = 39,
        kTable = 80,  // + editor::TableOp (10 commands)
    };

    /// @brief Rebuilds the menus in the current language (then recent files and
    /// marks).
    void retranslate();
    /// @brief Names of the available dictionaries, for the spelling menu.
    void set_dictionaries(std::vector<std::string> names);
    void set_checked(int id, bool checked);  ///< Sets the check mark of a command.
    void set_enabled(int id, bool enabled);  ///< Enables or disables a command.
    /// @brief The menus of the bar.
    [[nodiscard]] const std::vector<Submenu>& menus() const noexcept { return menus_; }

    /// @brief Formatting commands of the editor, in numbering order.
    enum class Format { Bold, Italic, Code, Link, Heading, Bullet, Numbered, Task, Quote };

    /// @brief Whether a submenu is open.
    [[nodiscard]] bool submenu_open() const noexcept { return submenu_ >= 0; }

    /// @brief The commands of every menu, for the palette.
    struct Command {
        std::string title;     ///< Text of the command.
        std::string shortcut;  ///< Keyboard shortcut shown.
        int id = -1;           ///< Command identifier.
    };
    [[nodiscard]] std::vector<Command> commands() const;  ///< Every command of every menu.
    /// @brief Runs a command and closes the menu.
    void activate(int id);

    /// @brief Updates the recent files menu.
    void update_recent_menu(const std::vector<std::string>& paths);

   private:
    void open(int menu);
    [[nodiscard]] int title_at(float x, float y) const;
    [[nodiscard]] SkRect title_rect(size_t menu) const;
    [[nodiscard]] SkRect dropdown_rect() const;
    [[nodiscard]] int item_at(float x, float y) const;
    [[nodiscard]] SkRect submenu_rect() const;
    [[nodiscard]] int subitem_at(float x, float y) const;
    [[nodiscard]] const std::vector<Item>& submenu_items() const;
    void draw_items(SkCanvas* canvas, const render::Theme& theme, const SkRect& box,
                    const std::vector<Item>& items, int hover) const;

    std::vector<Submenu> menus_;
    MenuCallbacks callbacks_;
    int active_dropdown_ = -1;  // -1 = none open
    int hover_item_ = -1;
    int recent_submenu_index_ = -1;  // index of the "File" menu
    std::vector<std::string> recent_paths_;
    Fade fade_;
    int submenu_ = -1;  // item whose submenu is open
    int sub_hover_ = -1;
};

}  // namespace vellum::ui
