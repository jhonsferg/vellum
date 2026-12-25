// SPDX-License-Identifier: MIT
#include "editor/undo_stack.h"

#include "editor/cursor.h"
#include "editor/text_buffer.h"

namespace vellum::editor {

void UndoStack::record_insert(size_t pos, std::string_view text) {
    undo_stack_.push_back({EditAction::Insert, pos, std::string(text)});
    if (undo_stack_.size() > kMaxDepth) {
        undo_stack_.erase(undo_stack_.begin());
    }
    redo_stack_.clear();
}

void UndoStack::record_delete(size_t pos, std::string_view text) {
    undo_stack_.push_back({EditAction::Delete, pos, std::string(text)});
    if (undo_stack_.size() > kMaxDepth) {
        undo_stack_.erase(undo_stack_.begin());
    }
    redo_stack_.clear();
}

void UndoStack::chain() {
    if (undo_stack_.size() > 1) {
        undo_stack_.back().chained = true;
    }
}

bool UndoStack::undo(TextBuffer& buf, Cursor& cur) {
    if (undo_stack_.empty()) return false;

    EditAction action = std::move(undo_stack_.back());
    undo_stack_.pop_back();

    switch (action.type) {
        case EditAction::Insert:
            // Text was inserted at action.position: remove it.
            buf.erase(action.position, action.text.size());
            cur.position = action.position;
            cur.selection_anchor = cur.position;
            break;

        case EditAction::Delete:
            // Text was removed at action.position: restore it.
            buf.insert(action.position, action.text);
            cur.position = action.position + action.text.size();
            cur.selection_anchor = cur.position;
            break;
    }

    const bool more = action.chained;
    redo_stack_.push_back(std::move(action));
    if (more) {
        undo(buf, cur);
    }
    return true;
}

bool UndoStack::redo(TextBuffer& buf, Cursor& cur) {
    if (redo_stack_.empty()) return false;

    EditAction action = std::move(redo_stack_.back());
    redo_stack_.pop_back();

    switch (action.type) {
        case EditAction::Insert:
            // Insert the text again.
            buf.insert(action.position, action.text);
            cur.position = action.position + action.text.size();
            cur.selection_anchor = cur.position;
            break;

        case EditAction::Delete:
            // Remove the text again.
            buf.erase(action.position, action.text.size());
            cur.position = action.position;
            cur.selection_anchor = cur.position;
            break;
    }

    undo_stack_.push_back(std::move(action));
    if (!redo_stack_.empty() && redo_stack_.back().chained) {
        redo(buf, cur);
    }
    return true;
}

void UndoStack::clear() {
    undo_stack_.clear();
    redo_stack_.clear();
}

}  // namespace vellum::editor
