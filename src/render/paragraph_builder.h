// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Layout of a parsed document into positioned blocks. */

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "include/core/SkImage.h"
#include "include/core/SkPicture.h"
#include "modules/skparagraph/include/FontCollection.h"
#include "modules/skparagraph/include/Paragraph.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "modules/skparagraph/include/ParagraphStyle.h"
#include "modules/skparagraph/include/TextStyle.h"
#include "modules/skunicode/include/SkUnicode.h"
#include "render/html.h"
#include "render/syntax_highlighter.h"
#include "render/theme.h"
#include "vellum/mdcore.hpp"

namespace vellum::render {

/// @brief Mark drawn to the left of the first block of a list item.
enum class ListMarker { None, Bullet, Number, TaskOpen, TaskDone };

/// @brief A block already arranged (layout and position computed). All the
/// geometry lives here so that drawing, selection, links and scrolling agree.
struct ParagraphBlock {
    VmdNodeType type = VMD_NODE_PARAGRAPH;                   ///< Kind of source node.
    std::unique_ptr<skia::textlayout::Paragraph> paragraph;  ///< Laid-out text.
    float indent_x = 0.0F;                                   ///< Indent from the content margin.
    std::string text;  ///< UTF-8 text of the block (selection and copy).

    // Position in document coordinates (without scroll).
    float top = 0.0F;     ///< Top edge.
    float height = 0.0F;  ///< Height.
    float width = 0.0F;   ///< Available width of the block.

    // Lists.
    unsigned list_depth = 0;               ///< Nesting level of the list.
    bool list_ordered = false;             ///< Whether the list is ordered.
    unsigned list_number = 0;              ///< Number of the item in an ordered list.
    ListMarker marker = ListMarker::None;  ///< Mark drawn before the block.
    std::unique_ptr<skia::textlayout::Paragraph> marker_paragraph;  ///< Laid-out list mark.

    unsigned heading_level = 0;  ///< 1-6, 0 = not a heading.
    std::string code_language;   ///< Language of a code block.

    // Quotes: X position (relative to the margin) of each vertical bar.
    bool is_blockquote = false;     ///< Whether it belongs to a quote.
    std::vector<float> quote_bars;  ///< Positions of the quote bars.

    // Link ranges, in UTF-16 units (those SkParagraph uses).
    /// @brief A clickable range.
    struct LinkRange {
        size_t glyph_start;  ///< First UTF-16 unit.
        size_t glyph_end;    ///< One past the last UTF-16 unit.
        std::string url;     ///< Link target.
    };
    std::vector<LinkRange> links;  ///< Links of the block.

    // Inline images, in the order of the paragraph placeholders. Each one takes a
    // U+FFFC character in `text`.
    /// @brief An image placed in the text.
    struct InlineImage {
        sk_sp<SkImage> image;  ///< Bitmap, if loaded.
        std::string source;    ///< Source as written in the document.
        std::string alt;       ///< Alternative text.
        float width = 0.0F;    ///< Drawing width.
        float height = 0.0F;   ///< Drawing height.
        // Formulas: drawn instead of `image`, resting on their baseline.
        sk_sp<SkPicture> formula;  ///< Drawn formula, used instead of the bitmap.
        float baseline = 0.0F;     ///< Distance from the top to the baseline.
        bool display = false;      ///< Display formula.
    };
    /// @brief One table cell.
    struct TableCell {
        std::unique_ptr<skia::textlayout::Paragraph> paragraph;  ///< Laid-out text.
        std::string text;                                        ///< Plain text.
        std::vector<LinkRange> links;                            ///< Links of the cell.
        std::vector<InlineImage> images;                         ///< Images of the cell.
    };
    /// @brief One table row.
    struct TableRow {
        std::vector<TableCell> cells;  ///< Cells, left to right.
        float height = 0.0F;           ///< Row height.
    };
    std::vector<TableRow> table_rows;  ///< Rows of a table block.
    std::vector<float> column_widths;  ///< Width of each column.

    std::vector<InlineImage> images;  ///< Inline images of the block.

    // Diagram already drawn (mermaid/plantuml blocks) and its natural size.
    sk_sp<SkPicture> diagram;     ///< Drawn diagram.
    float diagram_width = 0.0F;   ///< Natural width of the diagram.
    float diagram_height = 0.0F;  ///< Natural height of the diagram.
    // Colour of each quote bar; 0 = the accent colour.
    std::vector<SkColor> quote_colors;  ///< Colours of the quote bars.
    std::vector<int> quote_ids;         ///< tells consecutive quotes apart

    // Index of the recipe to (re)build it, or -1 if it is always built.
    int source = -1;  ///< Recipe index, or -1.

    /// @brief false: a lazy block not built (its height is estimated or the last
    /// one measured).
    [[nodiscard]] bool ready() const {
        return type == VMD_NODE_THEMATIC_BREAK || paragraph != nullptr || !table_rows.empty() ||
               diagram != nullptr;
    }
};

/// @brief GitHub-style heading anchor ("My section" -> "my-section").
std::string heading_slug(std::string_view text);

/// @brief Turns the tree of a Document into a flat list of positioned blocks.
class ParagraphBuilder {
   public:
    /// @brief `base_dir` resolves relative image paths.
    void build(const vellum::mdcore::Document& doc, const Theme& theme, float max_width,
               const std::string& base_dir = {});

    /// @brief Brings the layout up to date at minimal cost: nothing if still valid,
    /// only repositioning if the width changed, build() if the content did.
    void update(const vellum::mdcore::Document& doc, const Theme& theme, float max_width,
                const std::string& base_dir = {});
    /// @brief Lazy mode: paragraphs, code and tables are built only near the screen.
    /// The document must stay alive while the layout exists.
    void set_lazy(bool lazy) {
        lazy_ = lazy;
        valid_ = false;
    }
    /// @brief Builds what is visible from `offset` (plus a margin) and releases what
    /// is far.
    /// @return The scroll offset that keeps the same content on top.
    float ensure(float offset, float viewport);
    /// @brief Makes the text of blocks [first, last] available without moving
    /// anything.
    void ensure_text(size_t first, size_t last);
    [[nodiscard]] size_t ready_blocks() const;  ///< Number of blocks that are built.
    /// @brief Discards the blocks (their document is going away).
    [[nodiscard]] bool valid() const { return valid_; }
    /// @brief Removes every block.
    void clear() {
        blocks_.clear();
        deferred_.clear();
        content_height_ = 0.0F;
        valid_ = false;
    }
    /// @brief The document, the theme or an image changed.
    void invalidate() { valid_ = false; }
    /// @brief Repositions the built paragraphs at another width.
    /// @return false if build() is needed (some image sizes depend on the width).
    [[nodiscard]] bool reflow(const Theme& theme, float max_width);

    /// @brief Blocks in document order.
    [[nodiscard]] const std::vector<ParagraphBlock>& blocks() const { return blocks_; }

    /// @brief Height of the whole document.
    [[nodiscard]] float content_height() const { return content_height_; }

    /// @brief Index of the heading with GitHub-style slug `slug`, or -1.
    [[nodiscard]] int find_heading(std::string_view slug) const;

   private:
    // Context inherited from the containers (lists and quotes).
    struct Context {
        float indent = 0.0F;
        unsigned list_depth = 0;
        std::vector<float> quote_bars;
        bool tight = false;
        std::vector<SkColor> quote_colors;
        std::vector<int> quote_ids;
        size_t skip = 0;  // bytes of text to skip (alert marker)
    };

    class InlineRun;
    struct ImageRequest;

    // What is needed to build a lazy block later.
    struct Deferred {
        // A block, or the run of inline nodes of a tight list item.
        std::vector<vellum::mdcore::NodeView> nodes;
        bool inline_run = false;
        Context context;
        std::vector<std::pair<std::string, skia::textlayout::TextAlign>> align;
        bool has_text = false;  // it has been built at some point
    };
    bool defer(const vellum::mdcore::NodeView& node, const Context& ctx);
    void push_deferred(VmdNodeType type, const Context& ctx, Deferred deferred);
    bool materialize(size_t index);
    void release(size_t index);
    [[nodiscard]] float estimate_height(const Deferred& deferred, float width) const;

    void collect_block(const vellum::mdcore::NodeView& node, const Context& ctx);
    void collect_children(const std::vector<vellum::mdcore::NodeView>& children,
                          const Context& ctx);
    void add_list(const vellum::mdcore::NodeView& node, const Context& ctx);
    void add_code_block(const vellum::mdcore::NodeView& node, const Context& ctx);
    void add_alert_title(int kind, const Context& ctx);
    void add_html_block(const vellum::mdcore::NodeView& node, const Context& ctx);
    void add_table(const vellum::mdcore::NodeView& node, const Context& ctx);
    void add_math(const std::string& tex, bool display, const skia::textlayout::TextStyle& style,
                  InlineRun& run);
    void add_image(const ImageRequest& request, const skia::textlayout::TextStyle& style,
                   InlineRun& run);
    void apply_inline_tag(const html::Token& token, const skia::textlayout::TextStyle& style,
                          InlineRun& run);
    void flush_run(InlineRun& run);
    void visit_inline(const vellum::mdcore::NodeView& node,
                      const skia::textlayout::TextStyle& style, InlineRun& run);
    [[nodiscard]] skia::textlayout::TextStyle text_style(const Context& ctx) const;
    [[nodiscard]] skia::textlayout::ParagraphStyle block_style(
        const skia::textlayout::TextStyle& style) const;
    [[nodiscard]] ParagraphBlock make_block(VmdNodeType type, const Context& ctx) const;
    void place_blocks();
    static void size_table(ParagraphBlock& table, const Theme& theme);

    std::vector<ParagraphBlock> blocks_;
    SyntaxHighlighter syntax_highlighter_;
    float content_height_ = 0.0F;
    bool lazy_ = false;
    int quotes_ = 0;
    bool materializing_ = false;
    std::vector<Deferred> deferred_;
    Theme theme_copy_;
    bool valid_ = false;
    bool images_follow_width_ = false;  // some image is fitted to the width
    float min_reflow_width_ = 0.0F;     // below this, one would have to be shrunk

    // Alignment opened by HTML (<div align=center>…), which may span later Markdown
    // blocks.
    std::vector<std::pair<std::string, skia::textlayout::TextAlign>> align_stack_;

    // State valid only during build().
    const Theme* theme_ = nullptr;
    float max_width_ = 0.0F;
    std::string base_dir_;
};

}  // namespace vellum::render
