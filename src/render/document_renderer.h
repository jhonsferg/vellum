// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Drawing of a document, in preview or edit mode. */

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "editor/search.h"
#include "include/core/SkRect.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "render/live_preview.h"
#include "render/markdown_highlighter.h"
#include "render/paragraph_builder.h"
#include "render/theme.h"

class SkCanvas;

namespace vellum::render {

/// @brief Content area of the window (what the chrome does not take).
struct ContentViewport {
    float x = 0.0F;       ///< Left edge.
    float y = 0.0F;       ///< Top edge.
    float width = 0.0F;   ///< Width.
    float height = 0.0F;  ///< Height.
};

/// @brief Selection in the preview. Offsets are UTF-16 units.
struct SelectionInfo {
    bool active = false;     ///< Whether there is a selection.
    int start_block = -1;    ///< Block where it starts.
    size_t start_glyph = 0;  ///< UTF-16 offset in that block.
    int end_block = -1;      ///< Block where it ends.
    size_t end_glyph = 0;    ///< UTF-16 offset in that block.
};

/// @brief Position inside the preview.
struct TextPosition {
    int block = -1;    ///< Block index, or -1.
    size_t glyph = 0;  ///< UTF-16 offset in the block.
};

/// @brief Search match in the preview (byte offsets in the block text). The
/// list is sorted by block.
///
/// DocumentRenderer draws the document (preview or editor). The input
/// coordinates of its queries are "document" coordinates: relative to the
/// viewport, with the scroll already added.
struct TextMatch {
    int block = 0;     ///< Block of the match.
    size_t start = 0;  ///< First byte.
    size_t end = 0;    ///< One past the last byte.
};

/// @brief Draws a laid-out document or the editor text.
class DocumentRenderer {
   public:
    /// @brief Draws the preview.
    void draw_preview(SkCanvas* canvas, const ParagraphBuilder& paragraphs, const Theme& theme,
                      float scroll_offset, float viewport_height,
                      const SelectionInfo& selection = {},
                      const std::vector<TextMatch>* matches = nullptr, size_t current = 0);

    /// @brief Text position closest to a point.
    [[nodiscard]] static TextPosition hit_test(const ParagraphBuilder& paragraphs,
                                               const Theme& theme, float x, float y);
    /// @brief URL of the link under the point, or "".
    [[nodiscard]] static std::string link_at(const ParagraphBuilder& paragraphs, const Theme& theme,
                                             float x, float y);
    /// @brief Selected text of the preview.
    [[nodiscard]] static std::string selected_text(const ParagraphBuilder& paragraphs,
                                                   const SelectionInfo& selection);
    /// @brief Height of the whole laid-out document.
    [[nodiscard]] static float total_content_height(const ParagraphBuilder& paragraphs) {
        return paragraphs.content_height();
    }

    // --- Edit mode ---
    /// @brief Tells which words of a line are wrong; empty, no checking.
    using Speller = std::function<std::vector<vellum::editor::Range>(std::string_view)>;
    /// @brief Sets the spell checking callback.
    void set_speller(Speller speller) { speller_ = std::move(speller); }
    /// @brief The underlined word that contains `pos`, in the current layout.
    [[nodiscard]] std::optional<vellum::editor::Range> marked_at(std::string_view text,
                                                                 size_t pos) const;
    /// @brief Dims everything but the paragraph of the cursor.
    void set_focus(bool on) { focus_ = on; }
    /// @brief Live view: in the lines without the cursor, hides the markers and
    /// draws tables, images, formulas and diagrams formatted.
    void set_live(bool on) {
        if (on != live_) {
            live_ = on;
            invalidate();
        }
    }
    /// @brief Whether the live view is on.
    [[nodiscard]] bool live() const { return live_; }
    /// @brief Language of a code or data file, whose lines are coloured as that
    /// language and never read as Markdown; empty for Markdown.
    void set_source_language(std::string_view language) {
        if (language != source_language_) {
            source_language_ = language;
            invalidate();
        }
    }
    /// @brief Folder of the document, for the images of the blocks.
    void set_base_dir(const std::string& dir) {
        if (dir != base_dir_) {
            base_dir_ = dir;
            if (live_) {
                invalidate();
            }
        }
    }
    /// @brief An image arrived: the blocks waiting for it change size.
    void images_changed() {
        if (!blocks_.empty() || has_objects_) {
            invalidate();
        }
    }
    /// @brief Byte of the character of the task box drawn under the point.
    [[nodiscard]] std::optional<size_t> task_box_at(const Theme& theme, float content_width,
                                                    std::string_view text, float x, float y);
    /// @brief Room for the line numbers; the text starts to its right.
    [[nodiscard]] static float gutter_width(const Theme& theme, std::string_view text);
    /// @brief The theme changed: the text has to be laid out again.
    void invalidate() {
        edit_lines_.clear();
        edit_text_.clear();
        active_from_ = 1;
        active_to_ = 0;
        blocks_.clear();
        rendered_.clear();
        block_cache_.clear();
        has_objects_ = false;
        edit_width_ = 0.0F;
        other_width_ = 0.0F;
        other_heights_.clear();
    }
    /// @brief Draws the editor.
    void draw_edit(SkCanvas* canvas, const Theme& theme, float content_width, float viewport_height,
                   std::string_view text, size_t cursor_pos, size_t selection_anchor,
                   bool cursor_visible, float scroll_offset,
                   const std::vector<vellum::editor::Range>* matches = nullptr, size_t current = 0);
    /// @brief Where the last draw_edit() left the cursor, relative to the viewport,
    /// whether or not it was blinking; empty if it is inside a drawn block.
    [[nodiscard]] const std::optional<SkRect>& drawn_caret() const { return drawn_caret_; }
    /// @brief Cursor rectangle (byte `pos`) in document coordinates.
    [[nodiscard]] SkRect edit_caret_rect(const Theme& theme, float content_width,
                                         std::string_view text, size_t pos);
    /// @brief Byte offset closest to a point.
    [[nodiscard]] size_t edit_position_at(const Theme& theme, float content_width,
                                          std::string_view text, float x, float y);
    /// @brief Height of the whole editor text.
    [[nodiscard]] float edit_content_height(const Theme& theme, float content_width,
                                            std::string_view text);

   private:
    bool focus_ = false;
    bool live_ = false;
    size_t active_from_ = 1;  // empty while from > to
    size_t active_to_ = 0;
    std::string base_dir_;
    std::string source_language_;
    struct Rendered;
    std::vector<LineBlock> blocks_;
    std::vector<std::shared_ptr<Rendered>> rendered_;  // one per block
    // Keyed by the block text: typing elsewhere does not rebuild them.
    std::unordered_map<std::string, std::shared_ptr<Rendered>> block_cache_;
    Speller speller_;
    [[nodiscard]] std::vector<vellum::editor::Range> marks(std::string_view text,
                                                           size_t index) const;
    // Images or formulas between text were found: they may still be loading.
    mutable bool has_objects_ = false;
    // A line laid out, with what it hides and draws.
    struct Shaped {
        std::unique_ptr<skia::textlayout::Paragraph> paragraph;  // only if needed
        // A list item that wraps is split so that its rows hang under the text:
        // `head` holds the first `head_units`, and `paragraph` starts at `indent`.
        std::unique_ptr<skia::textlayout::Paragraph> head;
        size_t head_units = 0;
        float indent = 0.0F;
        std::vector<HiddenMark> marks;
        std::vector<ParagraphBlock::InlineImage> images;
    };
    struct EditLine {
        size_t start = 0;  // first byte in the text
        size_t length = 0;
        float top = 0.0F;
        float height = 0.0F;
        MarkdownState state;  // inherited from the previous lines
        Shaped shaped{};
        int block = -1;  // block of the live view it belongs to
        bool after_blank = true;
        std::shared_ptr<const InlineSpans> joined{};  // set by its paragraph, or null
    };
    // A block already arranged with the layout of the preview.
    struct Rendered {
        ParagraphBuilder layout;
        float top = 0.0F;  // where its content starts in the layout
        float height = 0.0F;
    };
    // Where a block of a list item starts, from the left margin.
    [[nodiscard]] static float block_indent(const Theme& theme, const LineBlock& block) {
        return static_cast<float>(block.indent) * theme.editor_font_size() * 0.5F;
    }
    void layout_blocks(const Theme& theme, float content_width, std::string_view text);
    [[nodiscard]] std::shared_ptr<Rendered> render_block(const Theme& theme, float content_width,
                                                         const std::string& source) const;
    /// @brief The line is part of a block currently shown drawn.
    [[nodiscard]] bool drawn_as_block(size_t index) const {
        return edit_lines_[index].block >= 0 && hides(index);
    }
    void layout_edit(const Theme& theme, float content_width, std::string_view text);
    [[nodiscard]] Shaped make_line(const Theme& theme, std::string_view content,
                                   const MarkdownState& state, bool first_line, bool hide,
                                   bool after_blank = true,
                                   const InlineSpans* joined = nullptr) const;
    /// @brief Lines [from, to] show as they are written.
    void activate(const Theme& theme, std::string_view text, size_t from, size_t to);
    void deactivate(const Theme& theme);
    void rebuild(const Theme& theme, std::string_view text, size_t from, size_t to);
    [[nodiscard]] bool hides(size_t index) const;
    /// @brief The hidden markers of a line; empty if it shows whole.
    [[nodiscard]] std::vector<HiddenMark> hidden_in(size_t index) const;
    /// @brief Paragraph position (UTF-16) that matches a byte of the line.
    [[nodiscard]] size_t unit_at(std::string_view text, size_t index, size_t offset) const;
    /// @brief Boxes of the positions [from, to) of a line, relative to its corner.
    [[nodiscard]] static std::vector<SkRect> line_boxes(const Shaped& shaped, size_t from,
                                                        size_t to);
    skia::textlayout::Paragraph& line_paragraph(const Theme& theme, std::string_view text,
                                                size_t index);
    [[nodiscard]] size_t edit_line_of(size_t pos) const;
    [[nodiscard]] size_t edit_line_at(float y) const;

    std::optional<SkRect> drawn_caret_;
    LinkDefinitions links_;
    std::vector<EditLine> edit_lines_;
    std::string edit_text_;
    float edit_width_ = 0.0F;
    // Heights measured with the previous width: switching between the editor and the
    // split view needs no new measurement while the text does not change.
    float other_width_ = 0.0F;
    std::vector<float> other_heights_;
};

}  // namespace vellum::render
