// SPDX-License-Identifier: MIT
// Side outline and back/forward.
#include <algorithm>
#include <filesystem>

#include "app/application.h"
#include "editor/outline.h"
#include "editor/preprocess.h"
#include "i18n/i18n.h"
#include "render/scrolling.h"

namespace vellum::app {

bool Application::outline_visible() const {
    return !reading_mode_ && outline_open_ &&
           gpu_context_.width() > 2 * static_cast<int>(ui::OutlinePanel::kWidth);
}

// Toolbar button: opens or closes the panel on the view it had.
void Application::toggle_outline() {
    outline_open_ = !outline_open_;
    relayout();
    needs_redraw_ = true;
}

// Shortcuts and menu: show that view, or close the panel if it already showed it.
void Application::show_panel(ui::OutlinePanel::Section section) {
    if (outline_open_ && outline_.section() == section) {
        toggle_outline();
        return;
    }
    outline_.set_section(section);
    outline_key_ = {};
    files_tab_ = 0;
    files_revision_ = 0;
    if (!outline_open_) {
        toggle_outline();
    }
    needs_redraw_ = true;
}

void Application::refresh_files() {
    const DocumentTab& tab = active_tab();
    if (files_tab_ != tab.id) {
        files_tab_ = tab.id;
        if (!tab.file_path.empty()) {
            files_.reveal(tab.file_path);
        } else if (files_.root().empty()) {
            std::error_code error;
            files_.set_root(std::filesystem::current_path(error).string());
        }
    }
    if (files_revision_ == files_.revision()) {
        return;
    }
    const bool first = files_revision_ == 0;
    files_revision_ = files_.revision();
    using Icon = ui::OutlinePanel::Icon;
    std::vector<ui::OutlinePanel::Entry> entries;
    entries.reserve(files_.rows().size());
    for (const FileTree::Row& row : files_.rows()) {
        const Icon icon = row.parent       ? Icon::Up
                          : !row.directory ? Icon::File
                          : row.open       ? Icon::FolderOpen
                                           : Icon::Folder;
        const std::string title =
            row.parent ? std::filesystem::path(files_.root()).filename().string() : row.name;
        entries.push_back({row.depth + 1, title, icon});
    }
    outline_.set_entries(std::move(entries), !first);
}

// What the panel highlights: the current heading or the open file.
size_t Application::panel_current() {
    if (outline_.section() == ui::OutlinePanel::Section::Outline) {
        return current_heading();
    }
    const std::string& open = active_tab().file_path;
    for (size_t i = 0; i < files_.rows().size(); ++i) {
        if (!open.empty() && files_.rows()[i].path == open) {
            return i;
        }
    }
    return static_cast<size_t>(-1);
}

void Application::panel_click(size_t entry) {
    if (outline_.section() == ui::OutlinePanel::Section::Outline) {
        jump_to_heading(entry);
        return;
    }
    if (entry >= files_.rows().size()) {
        return;
    }
    // A copy: changing the tree rebuilds the rows.
    const FileTree::Row row = files_.rows()[entry];
    if (row.parent) {
        files_.set_root(row.path);
    } else if (row.directory) {
        files_.toggle(row.path);
    } else {
        history_.visit(here());
        open_file_as_tab(row.path);
    }
    needs_redraw_ = true;
}

void Application::refresh_outline() {
    if (!outline_visible() || tabs_.empty()) {
        return;
    }
    if (outline_.section() == ui::OutlinePanel::Section::Files) {
        refresh_files();
        return;
    }
    DocumentTab& tab = active_tab();
    const bool edit = chrome_.view_mode() == ui::ViewMode::Edit;
    const OutlineKey key{tab.id, tab.revision, edit};
    if (key == outline_key_) {
        return;
    }
    outline_key_ = key;
    std::vector<ui::OutlinePanel::Entry> entries;
    collect_headings(entries, outline_targets_);
    outline_.set_entries(std::move(entries));
}

// Headings of the visible tab and where each one is: block in the view,
// position in the editor.
void Application::collect_headings(std::vector<ui::OutlinePanel::Entry>& entries,
                                   std::vector<size_t>& targets) {
    DocumentTab& tab = active_tab();
    entries.clear();
    targets.clear();
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        for (editor::Heading& heading : editor::outline(tab.text_buffer.content())) {
            targets.push_back(heading.offset);
            entries.push_back({heading.level, std::move(heading.title)});
        }
        return;
    }
    auto& builder = tab.paragraph_builder;
    for (size_t i = 0; i < builder.blocks().size(); ++i) {
        const unsigned level = builder.blocks()[i].heading_level;
        if (level != 0) {
            builder.ensure_text(i, i);  // only the text of the headings
            targets.push_back(i);
            // Formulas and images leave only a mark in the block text.
            std::string title = builder.blocks()[i].text;
            for (size_t at = title.find("\xEF\xBF\xBC"); at != std::string::npos;
                 at = title.find("\xEF\xBF\xBC", at)) {
                title.replace(at, 3, "\xE2\x80\xA6");
            }
            entries.push_back({level, std::move(title)});
        }
    }
}

// Last heading already passed.
size_t Application::current_heading() {
    DocumentTab& tab = active_tab();
    const bool edit = chrome_.view_mode() == ui::ViewMode::Edit;
    size_t current = static_cast<size_t>(-1);
    for (size_t i = 0; i < outline_targets_.size(); ++i) {
        const size_t target = outline_targets_[i];
        if (edit ? target > tab.cursor.position
                 : target >= tab.paragraph_builder.blocks().size() ||
                       tab.paragraph_builder.blocks()[target].top > tab.scroll_offset + 60.0F) {
            break;
        }
        current = i;
    }
    return current;
}

void Application::jump_to_heading(size_t index) {
    if (index < outline_targets_.size()) {
        jump_to(outline_targets_[index]);
    }
}

void Application::jump_to(size_t target) {
    history_.visit(here());
    DocumentTab& tab = active_tab();
    if (chrome_.view_mode() == ui::ViewMode::Edit) {
        tab.move_cursor(target, false);
        scroll_to(document_renderer_
                      .edit_caret_rect(theme_, content_width(), tab.text_buffer.content(), target)
                      .top() -
                  8.0F);
    } else {
        scroll_to_block(target);
    }
}

// With lazy layout the height above is known on arrival: aim again once the
// target is built.
void Application::scroll_to_block(size_t block) {
    for (int pass = 0; pass < 2; ++pass) {
        const auto& blocks = active_tab().paragraph_builder.blocks();
        if (block < blocks.size()) {
            scroll_to(blocks[block].top - 8.0F);
        }
    }
}

// "fn-N": note N of the list at the end; "fnref-N": where it is cited.
int Application::find_footnote(const std::string& anchor) {
    auto& builder = active_tab().paragraph_builder;
    if (builder.blocks().empty()) {
        return -1;
    }
    builder.ensure_text(0, builder.blocks().size() - 1);
    const auto& blocks = builder.blocks();
    size_t list = blocks.size();
    for (size_t i = blocks.size(); i-- > 0;) {
        if (blocks[i].heading_level != 0 && blocks[i].text == editor::footnotes_title()) {
            list = i;
            break;
        }
    }
    const std::string number = anchor.substr(anchor.find('-') + 1);
    if (anchor.starts_with("fnref-")) {
        const std::string mark = "[" + number + "]";
        for (size_t i = 0; i < list; ++i) {
            if (blocks[i].text.find(mark) != std::string::npos) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }
    int seen = 0;
    for (size_t i = list + 1; i < blocks.size(); ++i) {
        if (blocks[i].marker == render::ListMarker::Number && std::to_string(++seen) == number) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

Place Application::here() {
    const DocumentTab& tab = active_tab();
    return {tab.id, tab.file_path, tab.pending_anchor.value_or(tab.reading)};
}

void Application::navigate(int direction) {
    const auto place = direction < 0 ? history_.back(here()) : history_.forward(here());
    if (!place) {
        return;
    }
    const auto found = std::ranges::find(tabs_, place->tab, &DocumentTab::id);
    if (found != tabs_.end()) {
        const auto index = static_cast<size_t>(found - tabs_.begin());
        if (index != active_tab_index_) {
            activate_tab(index);
        }
    } else if (std::filesystem::is_regular_file(place->path)) {
        open_file_as_tab(place->path);
    } else {
        notify(tr("La pestaña de origen ya no existe"));
        return;
    }
    active_tab().pending_anchor = place->anchor;
    relayout();
    needs_redraw_ = true;
}

}  // namespace vellum::app
