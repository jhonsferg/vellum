// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Undo and redo history. */

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace vellum::editor {

class TextBuffer;
struct Cursor;

/// @brief A single edit, for undo/redo.
struct EditAction {
    /// @brief Kind of edit.
    enum Type { Insert, Delete };  ///< Kind of edit.
    Type type;                     ///< Kind of this edit.
    size_t position;               ///< offset where the edit happened
    /// @brief Text inserted or removed.
    std::string text;      // text inserted (Insert) or removed (Delete)
    bool chained = false;  ///< undone together with the previous one
};

/// @brief Undo/redo stack of the editor.
///
/// Every insertion or removal is recorded as an EditAction. undo() reverts the
/// last one and redo() applies it again. A new edit after an undo discards the
/// redo stack.
class UndoStack {
   public:
    /// @brief Records an insertion before it is applied.
    void record_insert(size_t pos, std::string_view text);

    /// @brief Records a removal before it is applied.
    void record_delete(size_t pos, std::string_view text);

    /// @brief The last recorded action forms a single step with the previous one.
    void chain();

    /// @brief Reverts the last action on `buf` and adjusts `cur`.
    /// @return false if there was nothing to undo.
    bool undo(TextBuffer& buf, Cursor& cur);

    /// @brief Applies again the last reverted action.
    /// @return false if there was nothing to redo.
    bool redo(TextBuffer& buf, Cursor& cur);

    /// @brief Empties both stacks (after saving the file, etc.).
    void clear();

    /// @brief Whether there is something to undo.
    [[nodiscard]] bool can_undo() const noexcept { return !undo_stack_.empty(); }
    /// @brief Whether there is something to redo.
    [[nodiscard]] bool can_redo() const noexcept { return !redo_stack_.empty(); }

   private:
    std::vector<EditAction> undo_stack_;
    std::vector<EditAction> redo_stack_;

    static constexpr size_t kMaxDepth = 1000;
};

}  // namespace vellum::editor
