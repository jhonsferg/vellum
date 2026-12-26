// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief The application: window, tabs and main loop. */

#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/config_manager.h"
#include "app/document_tab.h"
#include "app/file_tree.h"
#include "app/history.h"
#include "app/recent_files.h"
#include "app/recovery.h"
#include "app/session.h"
#include "app/storage.h"
#include "app/worker.h"
#include "editor/folder_search.h"
#include "editor/format.h"
#include "editor/search.h"
#include "editor/spelling.h"
#include "editor/table.h"
#include "i18n/i18n.h"
#include "platform/input.h"
#include "platform/window.h"
#include "render/document_renderer.h"
#include "render/gpu_context.h"
#include "render/theme.h"
#include "ui/chrome.h"
#include "ui/command_palette.h"
#include "ui/context_menu.h"
#include "ui/custom_menu.h"
#include "ui/dialog.h"
#include "ui/file_dialog.h"
#include "ui/find_bar.h"
#include "ui/outline_panel.h"

struct SDL_Cursor;
class SkCanvas;
class SkSurface;

namespace vellum::app {

/// @brief Whether the path has an image extension.
[[nodiscard]] bool is_image_file(const std::string& path);

class Script;

/// @brief Orchestrator of the application: owns the main window, the GPU
/// context (Skia/Vulkan) and the document tabs, and runs the main loop
/// (events → render → present).
class Application {
   public:
    /// @brief Without paths, the tabs of the last session are restored (or a
    /// welcome document).
    explicit Application(const std::vector<std::string>& paths = {}, bool remote_images = true);

    /// @brief Runs the main loop until the user closes the window.
    /// @return Exit code of the process.
    int run();

    ~Application();
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;

   private:
    // --- Tabs ---
    void add_tab(std::string source, const std::string& path,
                 std::optional<render::ScrollAnchor> anchor = {}, bool recent = true);
    // Session and tabs (application_tabs.cpp).
    void load_session();
    void restore_tabs();
    void save_session();
    [[nodiscard]] static Session::Tab position_of(const DocumentTab& tab);
    void remember_closed(const DocumentTab& tab);
    void reopen_closed();
    void close_other_tabs(uint64_t keep);
    void drag_tab(float x);
    void open_tab_menu(size_t index, float x, float y);
    void open_document_menu(float x, float y);
    void run_tab_action(int action);
    void activate_tab(size_t index);
    void close_tab(size_t index);
    void open_file_as_tab(const std::string& path);
    /// @brief Asks for confirmation if there are unsaved changes. false = do not
    /// discard.
    [[nodiscard]] bool confirm_discard(size_t index);
    void request_quit();

    // --- Events ---
    void handle_event(const platform::InputEvent& event);
    void handle_key(const platform::InputEvent& event);
    void handle_edit_key(const platform::InputEvent& event);
    void handle_mouse_down(float x, float y, int clicks);
    void select_unit(float local_x, float local_y);
    void handle_mouse_move(float x, float y);
    void follow_link(const std::string& url);
    static void open_external(const std::string& url);
#ifdef VELLUM_ENABLE_SCRIPTING
    void script_command(const std::string& command, const std::string& rest);
    void bench_frames(int frames);
    void print_stats(const std::string& label);
#endif

    // --- Toolbar, palette and reading mode (application_commands.cpp) ---
    void set_reading_mode(bool on);
    void run_tool(ui::Toolbar::Tool tool);
    void open_palette(bool headings_only = false);
    void run_palette(size_t index);
    bool palette_event(const platform::InputEvent& event);
    void open_from_dialog();
    void apply_format(ui::CustomMenu::Format format);
    void apply_edit(const editor::FormatEdit& edit);
    void menu_command(int id);
    void insert_snippet(int id);
    void insert_image();
    void step_heading(int direction);
    void show_shortcuts();
    void sync_menu();  // available marks and commands according to the state

    // --- Split view (application_split.cpp) ---
    [[nodiscard]] bool split_visible() const;
    [[nodiscard]] render::ContentViewport preview_viewport() const;
    void show_mode(ui::Chrome::Segment segment);
    void update_preview();
    void map_headings();
    [[nodiscard]] std::vector<std::pair<float, float>> scroll_pairs(float value, bool from_preview);
    void sync_preview();
    void set_preview_scroll(float offset);
    void scroll_preview(float delta);
    void tick_preview();
    void draw_preview_pane(SkCanvas* canvas);

    // --- Images and autosave (application_media.cpp) ---
    void insert_image_reference(const std::string& file);
    bool paste_image();
    void toggle_autosave();

    // --- Tables, search and modes (application_tools.cpp) ---
    void edit_table(editor::TableOp op);
    void copy_as_html();
    void open_folder_search();
    void update_folder_search();
    void open_search_hit(size_t index);
    void toggle_focus_mode();
    void toggle_typewriter();
    void toggle_live_editing();

    // --- Spell checker (application_tools.cpp) ---
    void apply_spelling();
    void apply_language();
    [[nodiscard]] Language configured_language() const;
    void set_interface_language(const std::string& language);
    void set_spelling(const std::string& language);
    void find_spelling_dictionaries();
    [[nodiscard]] std::string dictionary_name(const std::string& code) const;
    [[nodiscard]] std::optional<editor::Range> misspelled_at_cursor();
    void spell_action(int which);
    void autosave();
    void toggle_serif();
    void collect_headings(std::vector<ui::OutlinePanel::Entry>& entries,
                          std::vector<size_t>& targets);
    void jump_to(size_t target);

    // --- Actions ---
    void toggle_view();
    void copy();
    void cut();
    void paste();
    void select_all();
    void undo();
    void redo();
    void save_file();
    void save_file_as();
    void export_as(const std::string& extension);
    void print_document();
    void export_active(const std::string& path, bool open_after);
    bool write_active();

    // --- Protection of the user's work (application_files.cpp) ---
    using Choice = ui::MessageDialog::Button;
    /// @brief Asks inside the window and waits for the answer. `cancel` is what
    /// Escape means; the focus starts on `preferred` (or on `cancel`).
    int ask(const std::string& title, const std::string& message, std::vector<Choice> choices,
            int cancel, std::optional<int> preferred = std::nullopt);
    /// @brief Built-in file chooser; "" if cancelled.
    [[nodiscard]] std::string choose_file(ui::FileDialog::Mode mode, const std::string& title,
                                          const std::string& name,
                                          std::vector<std::string> extensions);
    /// @brief One loop iteration; dialogs also use it while they wait.
    void tick();
    void show_window();
    void wait_dialog();
    void modal_event(const platform::InputEvent& event);
    [[nodiscard]] bool modal() const {
        return message_dialog_.has_value() || file_dialog_.has_value();
    }
    void notify(std::string text);
    bool reload_active();
    void check_external_changes();
    void snapshot_unsaved(bool now = false);
    void forget_snapshot(DocumentTab& tab);
    void offer_recovery();
    void recover(const Recovery::Snapshot& snapshot);
    void after_edit();
    void setup_menu_callbacks();

    // --- Find and replace (application_find.cpp) ---
    struct FindKey {
        uint64_t tab = 0;
        uint64_t revision = 0;
        bool edit = false;
        std::string query;
        bool operator==(const FindKey&) const = default;
    };
    void open_find(bool replace);
    void close_find();
    void refresh_matches(bool reveal);
    void reveal_match();
    void step_match(int direction);
    void replace_current();
    void replace_all();
    [[nodiscard]] size_t match_count() const;
    bool find_key(const platform::InputEvent& event);
    bool find_click(float x, float y);

    // --- Outline and navigation (application_outline.cpp) ---
    struct OutlineKey {
        uint64_t tab = 0;
        uint64_t revision = 0;
        bool edit = false;
        bool operator==(const OutlineKey&) const = default;
    };
    [[nodiscard]] bool outline_visible() const;
    void toggle_outline();
    void show_panel(ui::OutlinePanel::Section section);
    void refresh_files();
    [[nodiscard]] size_t panel_current();
    void panel_click(size_t entry);
    void refresh_outline();
    [[nodiscard]] size_t current_heading();
    void jump_to_heading(size_t index);
    void scroll_to_block(size_t block);
    [[nodiscard]] int find_footnote(const std::string& anchor);
    [[nodiscard]] Place here();
    void navigate(int direction);

    // --- Preferences (application_config.cpp) ---
    [[nodiscard]] std::string config_path() const { return settings_.file().string(); }
    void load_config();
    void apply_config();
    void update_margin();
    void open_config();
    bool save_setting(const char* key, const ConfigValue& value);
    void cycle_theme();

    // --- Enlarged diagram (application_diagram.cpp) ---
    struct DiagramView {
        sk_sp<SkPicture> picture;
        float width = 0.0F;  // natural size
        float height = 0.0F;
        uint64_t tab = 0;
        uint64_t revision = 0;
        float scale = 1.0F;
        float x = 0.0F;  // corner of the diagram inside the view
        float y = 0.0F;
        bool dragging = false;
        float grab_x = 0.0F;
        float grab_y = 0.0F;
    };
    bool open_diagram(float x, float y);
    void fit_diagram();
    void zoom_diagram(float factor, float x, float y);
    bool diagram_event(const platform::InputEvent& event);
    void draw_diagram(SkCanvas* canvas);

    // --- Layout and drawing ---
    void relayout();
    [[nodiscard]] static std::string base_dir(const DocumentTab& tab);
    void draw_frame(SkCanvas* canvas);
    /// Size of the window in interface units, which is what everything is laid out in.
    [[nodiscard]] float view_width() const;
    [[nodiscard]] float view_height() const;
    void draw_empty_state(SkCanvas* canvas, const render::ContentViewport& vp) const;
    void save_screenshot(SkSurface* surface, const std::string& path);
    void scroll_to(float offset);
    void scroll_smooth(float delta);
    void animate_scroll();
    [[nodiscard]] float content_height();
    void set_zoom(float zoom);
    void apply_resize();
    void materialize_view();
    void update_tab_hover(float x, float y);
    void reload_changed_images();
    void update_hover(float x, float y);
    void set_cursor_shape(int shape);
    void reveal_caret();
    [[nodiscard]] render::ContentViewport compute_viewport() const;
    [[nodiscard]] float content_width() const;

    /// @brief The active tab.
    [[nodiscard]] DocumentTab& active_tab();
    /// @brief Display names for the tab bar.
    [[nodiscard]] std::vector<std::string> tab_display_names() const;

    platform::Window window_;
    float scale_ = window_.content_scale();  // of the screen the window is on
    render::GpuContext gpu_context_;
    render::Theme theme_;
    render::DocumentRenderer document_renderer_;
    ui::Chrome chrome_;
    ui::Toolbar toolbar_;
    ui::CommandPalette palette_;
    std::vector<std::function<void()>> palette_actions_;
    bool reading_mode_ = false;
    ui::CustomMenu custom_menu_;
    RecentFiles recent_files_;

    // Tabs.
    std::vector<DocumentTab> tabs_;
    size_t active_tab_index_ = 0;

    std::unique_ptr<Recovery> recovery_;
    uint64_t next_tab_id_ = 0;
    Session session_;
    std::string saved_session_;
    bool remember_tabs_ = false;
    std::vector<Session::Tab> closed_;
    ui::ContextMenu context_menu_;
    uint64_t menu_tab_ = 0;
    ui::FindBar find_bar_;
    FindKey find_key_;
    std::vector<render::TextMatch> matches_;  // preview
    std::vector<editor::Range> edit_matches_;
    size_t match_index_ = 0;
    ui::OutlinePanel outline_;
    int select_unit_ = 1;  // 2: by words, 3: by lines
    bool selecting_unit_ = false;
    editor::Range unit_start_;
    render::SelectionInfo unit_selection_;
    bool outline_open_ = false;
    bool split_ = false;
    bool focus_mode_ = false;
    bool typewriter_ = false;
    bool live_editing_ = false;
    bool searching_folder_ = false;
    editor::SpellChecker speller_;
    std::string spelling_loaded_ = "no";
    std::vector<editor::Dictionary> dictionaries_;
    uint64_t folder_search_id_ = 0;
    bool folder_loading_ = false;
    uint64_t export_count_ = 0;
    std::vector<std::string> suggestions_;
    editor::FolderIndex folder_index_;
    std::filesystem::path folder_root_;
    std::vector<editor::FolderIndex::Hit> folder_hits_;
    render::Theme preview_theme_;
    float preview_scroll_ = 0.0F;
    float synced_offset_ = -1.0F;                         // editor scroll offset already reflected
    std::vector<std::pair<size_t, size_t>> heading_map_;  // position in the text, block
    std::pair<uint64_t, uint64_t> preview_key_;           // tab and revision laid out
    std::pair<uint64_t, uint64_t> pending_key_;
    uint64_t pending_since_ms_ = 0;
    std::pair<uint64_t, uint64_t> autosave_key_;
    std::pair<uint64_t, uint64_t> autosaved_key_;
    uint64_t autosave_since_ms_ = 0;
    FileTree files_;
    uint64_t files_tab_ = 0;       // tab already revealed in the tree
    uint64_t files_revision_ = 0;  // tree already shown in the panel
    OutlineKey outline_key_;
    std::vector<size_t> outline_targets_;  // block (view) or offset (editor)
    History history_;
    std::optional<DiagramView> diagram_view_;
    const Storage storage_ = Storage::standard();
    ConfigManager settings_{storage_.config_file()};
    const Config& config_ = settings_.get();
    bool allow_remote_ = true;
    std::optional<size_t> dragged_tab_;
    float tab_press_x_ = 0.0F;
    bool tabs_moved_ = false;
    uint64_t last_snapshot_ms_ = 0;
    bool in_dialog_ = false;
    std::optional<ui::MessageDialog> message_dialog_;
    std::optional<ui::FileDialog> file_dialog_;
    std::optional<int> message_result_;
    std::optional<std::string> file_result_;
    std::string dialog_folder_;  // last folder visited
    std::string notice_;
    ui::Fade notice_fade_;
    uint64_t notice_until_ms_ = 0;
#ifdef VELLUM_ENABLE_SCRIPTING
    std::optional<int> scripted_answer_;
    std::string scripted_path_;  // target of "Save as" in scripts
    std::unique_ptr<Script> script_;
    std::string pending_shot_;
    int64_t next_step_ms_ = 0;
#endif

    bool running_ = true;

    // Animated scrolling.
    bool animating_ = false;
    bool follow_end_ = false;
    std::string tab_path_;  // path of the tab under the mouse
#ifdef VELLUM_ENABLE_SCRIPTING
    std::vector<float> animation_frames_ms_;
#endif
    float scroll_target_ = 0.0F;
    uint64_t last_animation_ns_ = 0;

    // Scrollbar, zoom and mouse.
    bool dragging_thumb_ = false;
    bool hover_scrollbar_ = false;
    float thumb_grab_ = 0.0F;
    float zoom_ = 1.0F;
    float mouse_x_ = -1.0F;
    float mouse_y_ = -1.0F;
    std::string hover_url_;
    std::array<SDL_Cursor*, 32> cursors_{};
    int cursor_shape_ = -1;

    bool resize_pending_ = false;
    int32_t resize_width_ = 0;
    int32_t resize_height_ = 0;
    std::atomic<bool> images_loaded_{false};
    uint32_t images_event_ = 0;
    bool window_shown_ = false;
    bool needs_redraw_ = true;

    // Selection (preview: range of blocks; editor: mouse drag).
    bool selecting_ = false;
    float press_x_ = 0.0F;
    float press_y_ = 0.0F;
    render::SelectionInfo selection_;

    // Cursor blink.
    bool cursor_visible_ = true;
    int64_t last_cursor_toggle_ms_ = 0;
    // Last member: destroyed first, waiting for whatever it is doing.
    std::unique_ptr<Worker> worker_;
    std::unique_ptr<Worker> exporter_;
};

}  // namespace vellum::app
