// SPDX-License-Identifier: MIT
#include "app/document_tab.h"

#include <algorithm>
#include <filesystem>
#include <fstream>

#include "editor/preprocess.h"
#include "editor/utf8.h"
#include "i18n/i18n.h"

namespace vellum::app {

namespace {

// Removes BOM and CR; the editor works with '\n' only.
void normalize(std::string& text, bool* bom, bool* crlf) {
    const bool has_bom = text.starts_with("\xEF\xBB\xBF");
    if (has_bom) {
        text.erase(0, 3);
    }
    const bool has_crlf = text.find("\r\n") != std::string::npos;
    std::erase(text, '\r');
    if (bom != nullptr) {
        *bom = has_bom;
        *crlf = has_crlf;
    }
}

}  // namespace

std::string DocumentTab::display_name() const {
    std::string name;
    if (file_path.empty()) {
        name = tr("Sin título");
    } else {
        name = std::filesystem::path(file_path).filename().string();
    }
    if (dirty) {
        name = "* " + name;
    }
    return name;
}

void DocumentTab::load(std::string source, std::string path) {
    normalize(source, &bom, &crlf);
    file_path = std::move(path);
    stamp = file_path.empty() ? FileStamp{} : stamp_of(file_path);
    missing = false;
    reading = {};
    ++revision;
    saved_content = source;
    text_buffer = editor::TextBuffer(std::move(source));
    cursor = {};
    undo_stack.clear();
    scroll_offset = 0.0F;
    dirty = false;
    reparse();
}

void DocumentTab::reparse() {
    paragraph_builder.clear();  // lazy blocks point into the previous tree
    document =
        vellum::mdcore::Document::parse(editor::preview_source(text_buffer.content(), file_path));
    stale = false;
    words_valid = false;
}

size_t DocumentTab::word_count() {
    if (!words_valid) {
        words = 0;
        bool in_word = false;
        for (const char c : text_buffer.content()) {
            const bool space = c == ' ' || c == '\n' || c == '\t';
            words += (!space && !in_word) ? 1 : 0;
            in_word = !space;
        }
        words_valid = true;
    }
    return words;
}

bool DocumentTab::save(std::string* error) {
    if (file_path.empty()) {
        return false;
    }
    std::string out = bom ? "\xEF\xBB\xBF" : "";
    for (const char c : text_buffer.content()) {
        if (c == '\n' && crlf) {
            out += '\r';
        }
        out += c;
    }
    const std::string failure = write_atomic(file_path, out);
    if (!failure.empty()) {
        if (error != nullptr) {
            *error = failure;
        }
        return false;
    }
    saved_content = text_buffer.content();
    stamp = stamp_of(file_path);
    missing = false;
    dirty = false;
    return true;
}

DiskState DocumentTab::check_disk(bool always_read) {
    if (file_path.empty()) {
        return DiskState::Unchanged;
    }
    const FileStamp now = stamp_of(file_path);
    if (!now.exists) {
        return stamp.exists ? DiskState::Deleted : DiskState::Unchanged;
    }
    if (!always_read && now == stamp) {
        return DiskState::Unchanged;
    }
    std::string error;
    std::optional<std::string> disk = read_text(file_path, error);
    if (!disk) {
        return DiskState::Unreadable;
    }
    normalize(*disk, nullptr, nullptr);
    // Same as what was saved, or as what is on screen: no conflict.
    if (*disk != saved_content && *disk != text_buffer.content()) {
        return DiskState::Changed;
    }
    saved_content = std::move(*disk);
    stamp = now;
    missing = false;
    dirty = text_buffer.content() != saved_content;
    return DiskState::Unchanged;
}

bool DocumentTab::reload(std::string* error) {
    std::string reason;
    std::optional<std::string> disk = read_text(file_path, reason);
    if (!disk) {
        if (error != nullptr) {
            *error = reason;
        }
        return false;
    }
    const size_t caret = cursor.position;
    const float offset = scroll_offset;
    load(std::move(*disk), file_path);
    // The cursor cannot stay in the middle of a character.
    size_t at = std::min(caret, text_buffer.size());
    while (at > 0 && at < text_buffer.size() &&
           (static_cast<unsigned char>(text_buffer.content()[at]) & 0xC0) == 0x80) {
        --at;
    }
    move_cursor(at, false);
    scroll_offset = offset;
    return true;
}

void DocumentTab::ignore_disk_version() { stamp = stamp_of(file_path); }

void DocumentTab::mark_missing() {
    stamp = {};
    missing = true;
    dirty = true;
}

void DocumentTab::update_dirty() {
    dirty = missing || text_buffer.content() != saved_content;
    stale = true;
    words_valid = false;
    ++revision;
}

bool DocumentTab::delete_selection() {
    if (!cursor.has_selection()) {
        return false;
    }
    const size_t from = cursor.selection_start();
    const size_t length = cursor.selection_end() - from;
    undo_stack.record_delete(from, text_buffer.content().substr(from, length));
    text_buffer.erase(from, length);
    move_cursor(from, false);
    update_dirty();
    return true;
}

void DocumentTab::insert_text(std::string_view text) {
    if (text.empty()) {
        return;
    }
    delete_selection();
    undo_stack.record_insert(cursor.position, text);
    text_buffer.insert(cursor.position, text);
    move_cursor(cursor.position + text.size(), false);
    update_dirty();
}

void DocumentTab::delete_backward() {
    if (delete_selection() || cursor.position == 0) {
        return;
    }
    cursor.selection_anchor = editor::utf8::prev(text_buffer.content(), cursor.position);
    delete_selection();
}

void DocumentTab::delete_forward() {
    if (delete_selection() || cursor.position >= text_buffer.size()) {
        return;
    }
    cursor.selection_anchor = editor::utf8::next(text_buffer.content(), cursor.position);
    delete_selection();
}

void DocumentTab::replace_range(size_t from, size_t to, std::string_view text) {
    to = std::min(to, text_buffer.size());
    if (from >= to) {
        return;
    }
    cursor.selection_anchor = from;
    cursor.position = to;
    delete_selection();
    if (!text.empty()) {
        undo_stack.record_insert(from, text);
        undo_stack.chain();
        text_buffer.insert(from, text);
        move_cursor(from + text.size(), false);
        update_dirty();
    }
}

void DocumentTab::move_cursor(size_t pos, bool extend) {
    cursor.position = std::min(pos, text_buffer.size());
    if (!extend) {
        cursor.selection_anchor = cursor.position;
    }
}

std::string DocumentTab::selection_text() const {
    if (!cursor.has_selection()) {
        return {};
    }
    const size_t from = cursor.selection_start();
    return std::string(text_buffer.content().substr(from, cursor.selection_end() - from));
}

void DocumentTab::undo() {
    if (undo_stack.undo(text_buffer, cursor)) {
        update_dirty();
    }
}

void DocumentTab::redo() {
    if (undo_stack.redo(text_buffer, cursor)) {
        update_dirty();
    }
}

}  // namespace vellum::app
