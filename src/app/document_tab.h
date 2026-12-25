// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief State of one open document. */

#include <optional>
#include <string>

#include "app/file_io.h"
#include "editor/cursor.h"
#include "editor/text_buffer.h"
#include "editor/undo_stack.h"
#include "render/paragraph_builder.h"
#include "render/scrolling.h"
#include "vellum/mdcore.hpp"

namespace vellum::app {

/// @brief State of the file with respect to what was loaded or saved.
enum class DiskState { Unchanged, Changed, Deleted, Unreadable };

/// @brief Complete state of a tab.
///
/// The edit buffer is the source of truth: it is loaded once and survives tab
/// switches; the syntax tree is regenerated from it with reparse().
struct DocumentTab {
    /// @brief Readable name for the tab bar (file name or "Untitled").
    [[nodiscard]] std::string display_name() const;

    /// @brief Replaces the content and resets cursor, history and state.
    void load(std::string source, std::string path = {});
    /// @brief Parses the current content of the buffer again.
    void reparse();
    /// @brief Writes the buffer to file_path with its original BOM and line endings.
    /// @return false if there is no path or it fails; `error` explains why.
    [[nodiscard]] bool save(std::string* error = nullptr);

    // --- Changes made by other programs ---
    // With `always_read` the content is compared even if date and size match.
    [[nodiscard]] DiskState check_disk(bool always_read = false);  ///< State of the file on disk.
    /// @brief Replaces the content with that on disk, keeping position and cursor.
    [[nodiscard]] bool reload(std::string* error = nullptr);
    /// @brief Do not warn about this disk version again (still checked on save).
    void ignore_disk_version();
    /// @brief The file disappeared: what is on screen becomes unsaved.
    void mark_missing();

    // --- Editing (recorded in the undo history) ---
    bool delete_selection();                  ///< Removes the selection; false if there was none.
    void update_dirty();                      ///< Recomputes `dirty`.
    void insert_text(std::string_view text);  ///< replaces the selection
    void delete_backward();                   ///< one UTF-8 character
    void delete_forward();                    ///< Deletes the character after the cursor.
    /// @brief Replaces [from, to) in a single undo step.
    void replace_range(size_t from, size_t to, std::string_view text);
    /// @brief Moves the cursor to `pos`; with `extend` the selection anchor stays.
    void move_cursor(size_t pos, bool extend);
    [[nodiscard]] std::string selection_text() const;  ///< Selected text.
    void undo();                                       ///< Reverts the last edit.
    void redo();                                       ///< Applies the reverted edit again.

    std::optional<vellum::mdcore::Document> document;  ///< Syntax tree of the text.
    render::ParagraphBuilder paragraph_builder;        ///< Layout of the preview.
    editor::TextBuffer text_buffer;                    ///< Text being edited.
    editor::Cursor cursor;                             ///< Cursor and selection.
    float scroll_offset = 0.0F;                        ///< Scroll position.
    std::string file_path;                             ///< Path, empty if never saved.
    bool dirty = false;                                ///< the buffer differs from what was saved
    std::string saved_content;                         ///< Text as last loaded or saved.
    FileStamp stamp;                                   ///< Date and size of the file when read.
    bool crlf = false;                                 ///< The file uses CRLF line endings.
    bool bom = false;                                  ///< The file starts with a byte order mark.
    bool missing = false;                              ///< The file disappeared from disk.
    uint64_t id = 0;                                   ///< identifies its recovery copies
    size_t snapshot_hash = 0;                          ///< Hash of the last recovery copy.
    // Position saved in the session, to be applied when laying out.
    /// @brief Position to restore on the next layout.
    std::optional<render::ScrollAnchor> pending_anchor;
    render::ScrollAnchor reading;  ///< last known reading position
    bool demo = false;             ///< welcome document: removed when another one is opened
    uint64_t revision = 0;         ///< changes with every modification of the text
    bool stale = false;            ///< there are edits the syntax tree does not reflect yet
    /// @brief Words in the buffer (recomputed only after editing).
    [[nodiscard]] size_t word_count();
    size_t words = 0;              ///< Cached word count.
    bool words_valid = false;      ///< Whether the cached count is current.
    editor::UndoStack undo_stack;  ///< Undo history.
};

}  // namespace vellum::app
