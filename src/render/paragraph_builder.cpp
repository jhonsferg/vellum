// SPDX-License-Identifier: MIT
#include "render/paragraph_builder.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <utility>

#include "editor/utf8.h"
#include "i18n/i18n.h"
#include "include/core/SkFont.h"
#include "include/core/SkString.h"
#include "modules/skparagraph/include/ParagraphStyle.h"
#include "render/diagram/diagram.h"
#include "render/emoji.h"
#include "render/fonts.h"
#include "render/image_store.h"
#include "render/math/math.h"
#include "render/scrolling.h"
#include "render/uri.h"

namespace vellum::render {

namespace textlayout = skia::textlayout;
using vellum::mdcore::NodeView;

namespace {

constexpr float kIndentStep = 28.0F;
constexpr float kQuoteStep = 18.0F;
constexpr float kMarginTop = 24.0F;
constexpr float kCellPadX = 10.0F;
constexpr float kCellPadY = 6.0F;
constexpr float kCodePad = 12.0F;
constexpr float kDiagramPad = 16.0F;

void collect_text(const NodeView& node, std::string& out) {
    if (node.type() == VMD_NODE_TEXT) {
        out.append(node.text());
    }
    (void)node.any_child([&](const NodeView& child) {
        collect_text(child, out);
        return false;
    });
}

bool is_inline(VmdNodeType type) {
    switch (type) {
        case VMD_NODE_TEXT:
        case VMD_NODE_EMPHASIS:
        case VMD_NODE_STRONG:
        case VMD_NODE_STRIKETHROUGH:
        case VMD_NODE_CODE_SPAN:
        case VMD_NODE_LINK:
        case VMD_NODE_IMAGE:
        case VMD_NODE_HTML_INLINE:
        case VMD_NODE_MATH:
            return true;
        default:
            return false;
    }
}

}  // namespace

// GitHub-style heading slug (for "#section" links).
std::string heading_slug(std::string_view text) {
    std::string out;
    for (char ch : text) {
        const auto c = static_cast<unsigned char>(ch);
        if (c >= 0x80 || std::isalnum(c) != 0 || c == '-' || c == '_') {
            out.push_back(c < 0x80 ? static_cast<char>(std::tolower(c)) : ch);
        } else if (c == ' ') {
            out.push_back('-');
        }
    }
    return out;
}

struct ParagraphBuilder::ImageRequest {
    std::string source;
    std::string alt;
    float width = 0.0F;
    float height = 0.0F;
    float max_width = 0.0F;
};

// Accumulates styled text in an SkParagraph, keeping alongside the plain text,
// the link ranges, the images and the open HTML tags.
class ParagraphBuilder::InlineRun {
   public:
    // Format introduced by an HTML tag not closed yet.
    struct Format {
        std::string tag;
        std::string link;
    };

    InlineRun(textlayout::ParagraphStyle style, const Theme& theme, float width)
        : max_width(width),
          style_(std::move(style)),
          align_(style_.getTextAlign()),
          theme_(theme) {}

    void add(std::string_view piece, const textlayout::TextStyle& style) {
        const size_t skipped = std::min(context.skip, piece.size());
        context.skip -= skipped;
        piece.remove_prefix(skipped);
        if (piece.empty()) {
            return;
        }
        builder().pushStyle(styled(style));
        builder().addText(piece.data(), piece.size());
        builder().pop();
        append_text(piece);
    }

    void add_placeholder(const textlayout::TextStyle& style, ParagraphBlock::InlineImage image) {
        // A display formula that opens the paragraph centres it.
        if (image.display && !builder_) {
            style_.setTextAlign(textlayout::TextAlign::kCenter);
        }
        builder().pushStyle(styled(style));
        builder().addPlaceholder(
            textlayout::PlaceholderStyle(image.width, image.height,
                                         image.formula ? textlayout::PlaceholderAlignment::kBaseline
                                                       : textlayout::PlaceholderAlignment::kMiddle,
                                         textlayout::TextBaseline::kAlphabetic, image.baseline));
        builder().pop();
        append_text("\xEF\xBF\xBC");
        images.push_back(std::move(image));
    }

    void open(const std::string& tag, const std::string& link = {}) {
        formats_.push_back({tag, link});
        if (!link.empty()) {
            link_start_ = units;
        }
    }

    void close(const std::string& tag) {
        for (auto it = formats_.rbegin(); it != formats_.rend(); ++it) {
            if (it->tag == tag) {
                end_link(it->link);
                formats_.erase(std::next(it).base());
                return;
            }
        }
    }

    [[nodiscard]] bool empty() const {
        return images.empty() && text.find_first_not_of(" \n\t") == std::string::npos;
    }

    // Builds the accumulated paragraph (laid out at `width`) and resets the text;
    // open tags stay active.
    void finish(ParagraphBlock& block, float width) {
        for (const Format& format : formats_) {
            end_link(format.link);
        }
        block.paragraph = builder().Build();
        block.paragraph->layout(std::max(width, 1.0F));
        block.text = std::move(text);
        block.links = std::move(links);
        block.images = std::move(images);
        reset();
    }

    void reset() {
        if (!images.empty() || builder_) {
            style_.setTextAlign(align_);
        }
        builder_.reset();
        text.clear();
        links.clear();
        images.clear();
        units = 0;
        link_start_ = 0;
    }

    std::string text;
    std::vector<ParagraphBlock::LinkRange> links;
    std::vector<ParagraphBlock::InlineImage> images;
    size_t units = 0;
    bool in_code = false;
    float max_width;           // to fit the images
    std::string current_link;  // Markdown link wrapping what is added
    Context context;
    VmdNodeType block_type = VMD_NODE_PARAGRAPH;
    unsigned heading_level = 0;

   private:
    textlayout::ParagraphBuilder& builder() {
        if (!builder_) {
            builder_ = textlayout::ParagraphBuilder::make(style_, shared_font_collection(),
                                                          shared_unicode());
        }
        return *builder_;
    }

    void append_text(std::string_view piece) {
        text.append(piece);
        units += editor::utf8::utf16_length(piece);
    }

    void end_link(const std::string& url) {
        if (!url.empty() && units > link_start_) {
            links.push_back({link_start_, units, url});
        }
    }

    [[nodiscard]] textlayout::TextStyle styled(textlayout::TextStyle style) const {
        for (const Format& format : formats_) {
            const std::string& tag = format.tag;
            auto decorate = [&](textlayout::TextDecoration line, SkColor color) {
                style.setDecoration(
                    static_cast<textlayout::TextDecoration>(style.getDecorationType() | line));
                style.setDecorationColor(color);
            };
            const SkFontStyle font = style.getFontStyle();
            if (tag == "b" || tag == "strong") {
                style.setFontStyle(
                    SkFontStyle(SkFontStyle::kBold_Weight, font.width(), font.slant()));
            } else if (tag == "i" || tag == "em") {
                style.setFontStyle(
                    SkFontStyle(font.weight(), font.width(), SkFontStyle::kItalic_Slant));
            } else if (tag == "u" || tag == "ins") {
                decorate(textlayout::kUnderline, style.getColor());
            } else if (tag == "s" || tag == "del" || tag == "strike") {
                decorate(textlayout::kLineThrough, theme_.quote_color);
            } else if (tag == "code" || tag == "kbd" || tag == "tt" || tag == "samp") {
                style.setFontFamilies({SkString(theme_.monospace_font_family.c_str())});
                SkPaint background;
                background.setColor(tag == "kbd" ? theme_.chrome_button_active_bg
                                                 : theme_.code_background_color);
                style.setBackgroundColor(background);
            } else if (tag == "mark") {
                SkPaint background;
                background.setColor(theme_.mark_background_color);
                style.setBackgroundColor(background);
                style.setColor(theme_.mark_text_color);
            } else if (tag == "sub" || tag == "sup") {
                const float size = style.getFontSize();
                style.setFontSize(size * 0.72F);
                style.setBaselineShift(tag == "sup" ? -size * 0.35F : size * 0.15F);
            }
            if (!format.link.empty()) {
                style.setColor(theme_.link_color);
                decorate(textlayout::kUnderline, theme_.link_color);
            }
        }
        return style;
    }

    textlayout::ParagraphStyle style_;
    textlayout::TextAlign align_;
    const Theme& theme_;
    std::unique_ptr<textlayout::ParagraphBuilder> builder_;
    std::vector<Format> formats_;
    size_t link_start_ = 0;
};

void ParagraphBuilder::build(const vellum::mdcore::Document& doc, const Theme& theme,
                             float max_width, const std::string& base_dir) {
    blocks_.clear();
    deferred_.clear();
    align_stack_.clear();
    theme_copy_ = theme;
    theme_ = &theme_copy_;
    max_width_ = std::max(max_width, 100.0F);
    base_dir_ = base_dir;
    images_follow_width_ = false;
    min_reflow_width_ = 0.0F;
    collect_block(doc.root(), Context{});
    place_blocks();
    theme_ = nullptr;
    valid_ = true;
}

void ParagraphBuilder::update(const vellum::mdcore::Document& doc, const Theme& theme,
                              float max_width, const std::string& base_dir) {
    if (valid_ && (max_width_ == std::max(max_width, 100.0F) || reflow(theme, max_width))) {
        return;
    }
    build(doc, theme, max_width, base_dir);
}

bool ParagraphBuilder::reflow(const Theme& theme, float max_width) {
    max_width = std::max(max_width, 100.0F);
    if (!valid_ || images_follow_width_ || max_width < min_reflow_width_) {
        return false;
    }
    max_width_ = max_width;
    theme_copy_ = theme;
    for (size_t i = 0; i < blocks_.size(); ++i) {
        ParagraphBlock& block = blocks_[i];
        block.width = std::max(max_width - block.indent_x, 40.0F);
        if (block.source >= 0) {
            // Lazy things are released: only what is seen gets rebuilt.
            release(i);
            block.height =
                estimate_height(deferred_[static_cast<size_t>(block.source)], block.width);
        } else if (block.type == VMD_NODE_TABLE) {
            size_table(block, theme);
        } else if (block.paragraph) {
            const float pad = block.type == VMD_NODE_CODE_BLOCK ? 2.0F * kCodePad : 0.0F;
            block.paragraph->layout(std::max(block.width - pad, 1.0F));
        }
    }
    place_blocks();
    return true;
}

textlayout::TextStyle ParagraphBuilder::text_style(const Context& ctx) const {
    textlayout::TextStyle style;
    // Quotes are dimmed; alerts are not.
    const bool muted = !ctx.quote_colors.empty() && ctx.quote_colors.back() == 0;
    style.setColor(muted ? theme_->quote_color : theme_->text_color);
    style.setFontFamilies({SkString(theme_->proportional_font_family.c_str())});
    style.setFontSize(theme_->base_font_size);
    style.setHeight(theme_->line_height_multiplier);
    style.setHeightOverride(true);
    return style;
}

ParagraphBlock ParagraphBuilder::make_block(VmdNodeType type, const Context& ctx) const {
    ParagraphBlock block;
    block.type = type;
    block.indent_x = ctx.indent;
    block.width = std::max(max_width_ - ctx.indent, 40.0F);
    block.list_depth = ctx.list_depth;
    block.is_blockquote = !ctx.quote_bars.empty();
    block.quote_bars = ctx.quote_bars;
    block.quote_colors = ctx.quote_colors;
    block.quote_ids = ctx.quote_ids;
    return block;
}

namespace {

bool has_image(const NodeView& node) {
    if (node.type() == VMD_NODE_IMAGE || (node.type() == VMD_NODE_HTML_INLINE &&
                                          node.text().find("<img") != std::string_view::npos)) {
        return true;
    }
    return node.any_child(has_image);
}

// Whether the text of a heading is just that of its text nodes, so that the
// outline and the anchors can be had without building it.
bool plain_heading(const NodeView& node) {
    return !node.any_child([](const NodeView& child) {
        const VmdNodeType type = child.type();
        const bool plain = type == VMD_NODE_TEXT || type == VMD_NODE_EMPHASIS ||
                           type == VMD_NODE_STRONG || type == VMD_NODE_STRIKETHROUGH ||
                           type == VMD_NODE_CODE_SPAN || type == VMD_NODE_LINK;
        return !plain || !plain_heading(child);
    });
}

}  // namespace

namespace {

struct Alert {
    int kind = -1;
    size_t length = 0;  // bytes (ASCII) taken by the marker
    bool only_marker = false;
};

// "> [!NOTE]" at the start of a quote (GitHub syntax).
Alert alert_of(const std::vector<NodeView>& children) {
    if (children.empty() || children.front().type() != VMD_NODE_PARAGRAPH) {
        return {};
    }
    std::string text;
    collect_text(children.front(), text);
    static constexpr std::string_view kMarks[] = {"[!NOTE]", "[!TIP]", "[!IMPORTANT]", "[!WARNING]",
                                                  "[!CAUTION]"};
    for (int kind = 0; kind < 5; ++kind) {
        const std::string_view mark = kMarks[kind];
        if (!text.starts_with(mark)) {
            continue;
        }
        size_t length = mark.size();
        while (length < text.size() && (text[length] == ' ' || text[length] == '\n')) {
            ++length;
        }
        return {kind, length, length == text.size()};
    }
    return {};
}

}  // namespace

void ParagraphBuilder::add_alert_title(int kind, const Context& ctx) {
    static constexpr const char* kIcons[] = {"ⓘ  ", "✦  ", "❖  ", "⚠  ", "⛔  "};
    static constexpr const char* kTitles[] = {"Nota", "Consejo", "Importante", "Atención",
                                              "Precaución"};
    textlayout::TextStyle style = text_style(ctx);
    style.setColor(theme_->alert_colors[static_cast<size_t>(kind)]);
    style.setFontStyle(SkFontStyle::Bold());
    InlineRun run(block_style(style), *theme_, std::max(max_width_ - ctx.indent, 40.0F));
    run.context = ctx;
    run.add(std::string(kIcons[kind]) + tr(kTitles[kind]), style);
    flush_run(run);
}

void ParagraphBuilder::collect_block(const NodeView& node, const Context& ctx) {
    if (lazy_ && !materializing_ && defer(node, ctx)) {
        return;
    }
    switch (node.type()) {
        case VMD_NODE_DOCUMENT:
            collect_children(node.children(), ctx);
            return;

        case VMD_NODE_BLOCKQUOTE: {
            Context inner = ctx;
            inner.quote_bars.push_back(ctx.indent + 2.0F);
            inner.indent += kQuoteStep;
            inner.tight = false;
            inner.quote_ids.push_back(++quotes_);
            auto children = node.children();
            const Alert alert = alert_of(children);
            inner.quote_colors.push_back(
                alert.kind < 0 ? 0 : theme_->alert_colors[static_cast<size_t>(alert.kind)]);
            if (alert.kind < 0) {
                collect_children(children, inner);
                return;
            }
            add_alert_title(alert.kind, inner);
            // The marker is left out of the first paragraph (which may end up empty).
            Context first = inner;
            first.skip = alert.length;
            if (!alert.only_marker) {
                collect_block(children.front(), first);
            }
            children.erase(children.begin());
            collect_children(children, inner);
            return;
        }

        case VMD_NODE_LIST:
            add_list(node, ctx);
            return;

        case VMD_NODE_TABLE:
            add_table(node, ctx);
            return;

        case VMD_NODE_CODE_BLOCK:
            add_code_block(node, ctx);
            return;

        case VMD_NODE_HTML_BLOCK:
            add_html_block(node, ctx);
            return;

        case VMD_NODE_THEMATIC_BREAK:
            blocks_.push_back(make_block(VMD_NODE_THEMATIC_BREAK, ctx));
            return;

        case VMD_NODE_PARAGRAPH:
        case VMD_NODE_HEADING: {
            textlayout::TextStyle style = text_style(ctx);
            const unsigned level = node.type() == VMD_NODE_HEADING ? node.detail() : 0;
            if (level > 0) {
                style.setColor(level == 6 ? theme_->quote_color : theme_->heading_color);
                style.setFontSize(theme_->base_font_size * theme_->heading_scale(level));
                style.setFontStyle(SkFontStyle::Bold());
                // Large titles look loose unless tightened a little.
                if (level <= 3) {
                    style.setLetterSpacing(-0.012F * style.getFontSize());
                }
            }
            textlayout::ParagraphStyle paragraph_style = block_style(style);

            InlineRun run(paragraph_style, *theme_, std::max(max_width_ - ctx.indent, 40.0F));
            run.context = ctx;
            run.block_type = node.type();
            run.heading_level = level;
            const size_t before = blocks_.size();
            for (const NodeView& child : node.children()) {
                visit_inline(child, style, run);
            }
            if (!run.empty() || blocks_.size() == before) {
                flush_run(run);
            }
            return;
        }

        default:
            return;
    }
}

// The items of tight lists carry inline text directly under the LIST_ITEM (no
// PARAGRAPH): each inline run is grouped into a paragraph.
void ParagraphBuilder::collect_children(const std::vector<NodeView>& children, const Context& ctx) {
    const textlayout::TextStyle style = text_style(ctx);
    InlineRun run(block_style(style), *theme_, std::max(max_width_ - ctx.indent, 40.0F));
    run.context = ctx;
    std::vector<NodeView> pending;  // inline run not built yet

    auto flush = [&] {
        if (!pending.empty()) {
            if (lazy_ && !materializing_ && std::ranges::none_of(pending, has_image)) {
                push_deferred(VMD_NODE_PARAGRAPH, ctx,
                              {std::move(pending), true, ctx, align_stack_});
            } else {
                for (const NodeView& node : pending) {
                    visit_inline(node, style, run);
                }
                if (!run.empty()) {
                    flush_run(run);
                }
                run.reset();
            }
        }
        pending.clear();
    };

    for (const NodeView& child : children) {
        if (is_inline(child.type())) {
            pending.push_back(child);
        } else {
            flush();
            collect_block(child, ctx);
        }
    }
    flush();
}

void ParagraphBuilder::add_list(const NodeView& node, const Context& ctx) {
    const bool ordered = (node.flags() & VMD_FLAG_ORDERED) != 0;
    unsigned number = node.detail();

    Context item_ctx = ctx;
    item_ctx.indent += kIndentStep;
    item_ctx.tight = true;

    for (const NodeView& item : node.children()) {
        if (item.type() != VMD_NODE_LIST_ITEM) {
            continue;
        }
        const size_t first = blocks_.size();
        Context inner = item_ctx;
        inner.list_depth = ctx.list_depth + 1;
        collect_children(item.children(), inner);

        // An empty item, or one starting with another list, needs a line of its own.
        if (blocks_.size() == first || blocks_[first].marker != ListMarker::None) {
            ParagraphBlock empty = make_block(VMD_NODE_PARAGRAPH, item_ctx);
            InlineRun run({}, *theme_, item_ctx.indent);
            run.add(" ", text_style(item_ctx));
            run.finish(empty, empty.width);
            blocks_.insert(blocks_.begin() + static_cast<std::ptrdiff_t>(first), std::move(empty));
        }

        ParagraphBlock& head = blocks_[first];
        if (head.type == VMD_NODE_PARAGRAPH) {
            head.type = VMD_NODE_LIST_ITEM;
        }
        head.list_depth = ctx.list_depth;
        head.list_ordered = ordered;
        head.list_number = ordered ? number : 0;

        const unsigned flags = item.flags();
        if ((flags & VMD_FLAG_TASK) != 0) {
            head.marker =
                (flags & VMD_FLAG_TASK_CHECKED) != 0 ? ListMarker::TaskDone : ListMarker::TaskOpen;
        } else if (ordered) {
            head.marker = ListMarker::Number;
            textlayout::TextStyle style = text_style(ctx);
            textlayout::ParagraphStyle paragraph_style;
            paragraph_style.setTextStyle(style);
            paragraph_style.setTextAlign(textlayout::TextAlign::kRight);
            auto builder = textlayout::ParagraphBuilder::make(
                paragraph_style, shared_font_collection(), shared_unicode());
            const std::string label = std::to_string(number) + ".";
            builder->addText(label.data(), label.size());
            head.marker_paragraph = builder->Build();
            head.marker_paragraph->layout(theme_->base_font_size * 4.0F);
        } else {
            head.marker = ListMarker::Bullet;
        }
        ++number;
    }
}

void ParagraphBuilder::add_code_block(const NodeView& node, const Context& ctx) {
    std::string code;
    for (const NodeView& child : node.children()) {
        collect_text(child, code);
    }
    const std::string language(node.text());

    // ```math is a display formula; like diagrams, it can be enlarged.
    std::optional<diagram::Diagram> drawn;
    if (language == "math") {
        if (auto formula = math::build(code, theme_->base_font_size * 1.15F, theme_->text_color,
                                       true, max_width_)) {
            drawn = diagram::Diagram{std::move(formula->picture), formula->width, formula->height};
        }
    } else {
        drawn = diagram::build(language, code, *theme_);
    }
    if (drawn) {
        ParagraphBlock block = make_block(VMD_NODE_CODE_BLOCK, ctx);
        block.diagram = std::move(drawn->picture);
        block.diagram_width = drawn->width;
        block.diagram_height = drawn->height;
        block.text = std::move(code);
        block.code_language = language;
        blocks_.push_back(std::move(block));
        return;
    }

    textlayout::TextStyle base = text_style(ctx);
    base.setColor(theme_->text_color);
    base.setFontFamilies({SkString(theme_->monospace_font_family.c_str())});
    base.setFontSize(theme_->base_font_size * 0.9F);

    textlayout::ParagraphStyle paragraph_style;
    paragraph_style.setTextStyle(base);
    auto builder = textlayout::ParagraphBuilder::make(paragraph_style, shared_font_collection(),
                                                      shared_unicode());

    std::string_view shown = code;
    if (!shown.empty() && shown.back() == '\n') {
        shown.remove_suffix(1);
    }

    if (!language.empty() && SyntaxHighlighter::is_supported_language(language)) {
        for (const SyntaxToken& token : syntax_highlighter_.highlight(shown, language)) {
            textlayout::TextStyle style = base;
            switch (token.type) {
                case SyntaxTokenType::Keyword:
                    style.setColor(theme_->syntax_keyword_color);
                    break;
                case SyntaxTokenType::String:
                    style.setColor(theme_->syntax_string_color);
                    break;
                case SyntaxTokenType::Comment:
                    style.setColor(theme_->syntax_comment_color);
                    break;
                case SyntaxTokenType::Number:
                    style.setColor(theme_->syntax_number_color);
                    break;
                case SyntaxTokenType::Function:
                    style.setColor(theme_->syntax_function_color);
                    break;
                case SyntaxTokenType::Type:
                    style.setColor(theme_->syntax_type_color);
                    break;
                case SyntaxTokenType::Operator:
                    style.setColor(theme_->syntax_operator_color);
                    break;
                case SyntaxTokenType::Punctuation:
                    style.setColor(theme_->syntax_punctuation_color);
                    break;
                case SyntaxTokenType::Added:
                    style.setColor(theme_->diff_added_color);
                    break;
                case SyntaxTokenType::Removed:
                    style.setColor(theme_->diff_removed_color);
                    break;
                case SyntaxTokenType::Plain:
                    break;
            }
            builder->pushStyle(style);
            builder->addText(shown.data() + token.offset, token.length);
            builder->pop();
        }
    } else {
        builder->addText(shown.data(), shown.size());
    }

    ParagraphBlock block = make_block(VMD_NODE_CODE_BLOCK, ctx);
    block.paragraph = builder->Build();
    block.text = std::move(code);
    block.code_language =
        diagram::is_diagram_language(language) ? language + " · sin vista de diagrama" : language;
    // The language label goes top right: the code does not run into it.
    float label = 0.0F;
    if (!block.code_language.empty()) {
        label = ui_font(11.0F).measureText(block.code_language.data(), block.code_language.size(),
                                           SkTextEncoding::kUTF8) +
                8.0F;
    }
    block.paragraph->layout(std::max(block.width - (2.0F * kCodePad) - label, 40.0F));
    blocks_.push_back(std::move(block));
}

textlayout::ParagraphStyle ParagraphBuilder::block_style(const textlayout::TextStyle& style) const {
    textlayout::ParagraphStyle paragraph_style;
    paragraph_style.setTextStyle(style);
    if (!align_stack_.empty()) {
        paragraph_style.setTextAlign(align_stack_.back().second);
    }
    return paragraph_style;
}

void ParagraphBuilder::flush_run(InlineRun& run) {
    ParagraphBlock block = make_block(run.block_type, run.context);
    block.heading_level = run.heading_level;
    run.finish(block, block.width);
    blocks_.push_back(std::move(block));
}

void ParagraphBuilder::apply_inline_tag(const html::Token& token,
                                        const textlayout::TextStyle& style, InlineRun& run) {
    const std::string& tag = token.value;
    if (token.kind == html::Token::Kind::Close) {
        run.close(tag);
        return;
    }
    if (tag == "br") {
        run.add("\n", style);
    } else if (tag == "img") {
        ImageRequest request{token.attribute("src"), token.attribute("alt")};
        const std::string width = token.attribute("width");
        const std::string height = token.attribute("height");
        request.width = std::strtof(width.c_str(), nullptr);
        if (width.ends_with('%')) {
            images_follow_width_ = true;
            request.width *= run.max_width / 100.0F;
        }
        request.height = height.ends_with('%') ? 0.0F : std::strtof(height.c_str(), nullptr);
        add_image(request, style, run);
    } else if (tag == "a") {
        run.open(tag, token.attribute("href"));
    } else {
        run.open(tag);
    }
}

// Native viewer without an HTML engine. The usual tags of a README are
// interpreted (paragraphs, headings, alignment, format, links, images, lists
// and rows); of the rest only the text is shown.
void ParagraphBuilder::add_html_block(const NodeView& node, const Context& ctx) {
    std::string source;
    for (const NodeView& child : node.children()) {
        collect_text(child, source);
    }

    textlayout::TextStyle style = text_style(ctx);
    unsigned heading = 0;
    bool preformatted = false;
    bool pending_space = false;
    bool at_start = true;
    const float width = std::max(max_width_ - ctx.indent, 40.0F);
    std::unique_ptr<InlineRun> run;

    auto current = [&]() -> InlineRun& {
        if (!run) {
            run = std::make_unique<InlineRun>(block_style(style), *theme_, width);
            run->context = ctx;
            run->block_type = VMD_NODE_HTML_BLOCK;
            run->heading_level = heading;
        }
        return *run;
    };
    auto flush = [&] {
        if (run && !run->empty()) {
            flush_run(*run);
        }
        run.reset();
        pending_space = false;
        at_start = true;
    };
    auto align_of = [](const std::string& value) {
        return value == "center"  ? textlayout::TextAlign::kCenter
               : value == "right" ? textlayout::TextAlign::kRight
                                  : textlayout::TextAlign::kLeft;
    };

    for (const html::Token& token : html::tokenize(source)) {
        const std::string& tag = token.value;
        const bool opening = token.kind == html::Token::Kind::Open;

        if (token.kind == html::Token::Kind::Text) {
            std::string text;
            for (char c : tag) {
                const bool space = c == ' ' || c == '\n' || c == '\t' || c == '\r';
                if (!preformatted && space) {
                    pending_space = true;
                    continue;
                }
                if (pending_space && !at_start) {
                    text.push_back(' ');
                }
                pending_space = false;
                at_start = false;
                text.push_back(c);
            }
            if (!text.empty()) {
                current().add(text, style);
            }
            continue;
        }

        const bool is_heading = tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6';
        const bool is_block = is_heading || tag == "p" || tag == "div" || tag == "center" ||
                              tag == "li" || tag == "ul" || tag == "ol" || tag == "tr" ||
                              tag == "table" || tag == "details" || tag == "summary" ||
                              tag == "blockquote" || tag == "pre" || tag == "section";
        if (tag == "hr" && opening) {
            flush();
            blocks_.push_back(make_block(VMD_NODE_THEMATIC_BREAK, ctx));
            continue;
        }
        if (is_block) {
            flush();
            const std::string align = tag == "center" ? "center" : token.attribute("align");
            if (opening && !align.empty()) {
                align_stack_.emplace_back(tag, align_of(align));
            } else if (!opening && !align_stack_.empty() && align_stack_.back().first == tag) {
                align_stack_.pop_back();
            }
            if (is_heading) {
                heading = opening ? static_cast<unsigned>(tag[1] - '0') : 0;
                style = text_style(ctx);
                if (opening) {
                    style.setColor(theme_->heading_color);
                    style.setFontSize(theme_->base_font_size * theme_->heading_scale(heading));
                    style.setFontStyle(SkFontStyle::Bold());
                }
            }
            preformatted = tag == "pre" ? opening : preformatted;
            if (opening && tag == "li") {
                current().add("•  ", style);
            } else if (opening && tag == "summary") {
                current().add("▾ ", style);
                current().open("b");
            }
            continue;
        }
        if (tag == "td" || tag == "th") {
            if (opening && run && !run->empty()) {
                run->add("    ", style);
            }
            continue;
        }
        // The pending space goes before the tag opens, so that it does not inherit its
        // underline or background.
        if (opening) {
            if (pending_space && !at_start) {
                current().add(" ", style);
            }
            pending_space = false;
            at_start = tag == "br" || (at_start && tag != "img");
        }
        apply_inline_tag(token, style, current());
    }
    flush();
}

void ParagraphBuilder::add_table(const NodeView& node, const Context& ctx) {
    ParagraphBlock table = make_block(VMD_NODE_TABLE, ctx);

    bool header = true;
    for (const NodeView& row : node.children()) {
        if (row.type() != VMD_NODE_TABLE_ROW) {
            continue;
        }
        ParagraphBlock::TableRow table_row;
        for (const NodeView& cell : row.children()) {
            if (cell.type() != VMD_NODE_TABLE_CELL) {
                continue;
            }
            textlayout::TextStyle style = text_style(ctx);
            style.setFontSize(theme_->base_font_size * 0.9F);
            if (header) {
                style.setColor(theme_->heading_color);
                style.setFontStyle(SkFontStyle::Bold());
            }
            textlayout::ParagraphStyle paragraph_style;
            paragraph_style.setTextStyle(style);
            if (cell.detail() == 2) {
                paragraph_style.setTextAlign(textlayout::TextAlign::kCenter);
            } else if (cell.detail() == 3) {
                paragraph_style.setTextAlign(textlayout::TextAlign::kRight);
            }

            InlineRun run(paragraph_style, *theme_,
                          std::min(table.width, 480.0F) - (2.0F * kCellPadX));
            for (const NodeView& child : cell.children()) {
                visit_inline(child, style, run);
            }
            ParagraphBlock tmp;
            run.finish(tmp, 100000.0F);
            table_row.cells.push_back({std::move(tmp.paragraph), std::move(tmp.text),
                                       std::move(tmp.links), std::move(tmp.images)});
        }
        table.table_rows.push_back(std::move(table_row));
        header = false;
    }

    for (size_t r = 0; r < table.table_rows.size(); ++r) {
        const auto& row = table.table_rows[r];
        for (size_t c = 0; c < row.cells.size(); ++c) {
            if (c > 0) {
                table.text.push_back('\t');
            }
            table.text.append(row.cells[c].text);
        }
        if (r + 1 < table.table_rows.size()) {
            table.text.push_back('\n');
        }
    }
    size_table(table, *theme_);
    if (table.column_widths.empty()) {
        return;
    }
    blocks_.push_back(std::move(table));
}

// Shares the width among columns and repositions the cells.
void ParagraphBuilder::size_table(ParagraphBlock& table, const Theme& theme) {
    // Column widths from the content; shared out if they do not fit.
    size_t columns = 0;
    for (const auto& row : table.table_rows) {
        columns = std::max(columns, row.cells.size());
    }
    if (columns == 0) {
        return;
    }
    table.column_widths.assign(columns, 40.0F);
    for (const auto& row : table.table_rows) {
        for (size_t c = 0; c < row.cells.size(); ++c) {
            table.column_widths[c] =
                std::max(table.column_widths[c], row.cells[c].paragraph->getMaxIntrinsicWidth() +
                                                     (2.0F * kCellPadX) + 1.0F);
        }
    }
    float total = 0.0F;
    for (float w : table.column_widths) {
        total += w;
    }
    if (total > table.width) {
        // Narrow columns keep their width; wide ones split the rest.
        const float fair = table.width / static_cast<float>(columns);
        float fixed = 0.0F;
        float wide = 0.0F;
        for (float w : table.column_widths) {
            (w <= fair ? fixed : wide) += w;
        }
        for (float& w : table.column_widths) {
            if (w > fair) {
                w = w * (table.width - fixed) / wide;
            }
        }
    }

    for (auto& row : table.table_rows) {
        float height = theme.base_font_size * theme.line_height_multiplier;
        for (size_t c = 0; c < row.cells.size(); ++c) {
            row.cells[c].paragraph->layout(
                std::max(table.column_widths[c] - (2.0F * kCellPadX), 1.0F));
            height = std::max(height, row.cells[c].paragraph->getHeight());
        }
        row.height = height + (2.0F * kCellPadY);
    }
}

// Images are inline (as placeholders), so several in a row (badges) sit side by
// side. If one cannot be shown, its alternative text stays, linked to the URL
// when it is remote.
void ParagraphBuilder::add_image(const ImageRequest& request, const textlayout::TextStyle& style,
                                 InlineRun& run) {
    if (request.source.empty()) {
        return;
    }
    const ImageResult result = ImageStore::instance().get(request.source, base_dir_, run.max_width,
                                                          request.width, request.height);
    if (result.state == ImageState::Ready) {
        // Can it be re-laid at another width without resizing?
        constexpr float kMaxIndent = 200.0F;
        if (result.width >= run.max_width - 0.5F) {
            images_follow_width_ = true;
        } else {
            min_reflow_width_ = std::max(min_reflow_width_, result.width + kMaxIndent);
        }
        ParagraphBlock::InlineImage image;
        image.image = result.image;
        image.source = request.source;
        image.alt = request.alt;
        image.width = result.width;
        image.height = result.height;
        run.add_placeholder(style, std::move(image));
        return;
    }

    const bool remote = uri::is_remote(request.source);
    const char* reason = result.state == ImageState::Loading    ? "cargando…"
                         : result.state == ImageState::Disabled ? "imagen remota"
                                                                : "imagen no disponible";
    textlayout::TextStyle muted = style;
    muted.setColor(theme_->quote_color);
    const size_t start = run.units;
    run.add("🖼 " + (request.alt.empty() ? request.source : request.alt) + " (" + reason + ")",
            muted);
    // Inside a link the outer link wins.
    if (remote && run.current_link.empty()) {
        run.links.push_back({start, run.units, request.source});
    }
}

// If it cannot be typeset, its code is shown.
void ParagraphBuilder::add_math(const std::string& tex, bool display,
                                const textlayout::TextStyle& style, InlineRun& run) {
    const std::string source = (display ? "$$" : "$") + tex + (display ? "$$" : "$");
    auto formula = math::build(tex, style.getFontSize() * (display ? 1.15F : 1.05F),
                               style.getColor(), display, run.max_width);
    if (!formula) {
        textlayout::TextStyle code = style;
        code.setFontFamilies({SkString(theme_->monospace_font_family.c_str())});
        code.setColor(theme_->code_text_color);
        run.add(source, code);
        return;
    }
    // Wider than the column: scaled down as a whole.
    const float scale = std::min(1.0F, run.max_width / formula->width);
    if (scale < 1.0F) {
        images_follow_width_ = true;
    } else {
        constexpr float kMaxIndent = 200.0F;
        min_reflow_width_ = std::max(min_reflow_width_, formula->width + kMaxIndent);
    }
    ParagraphBlock::InlineImage image;
    image.alt = source;
    image.width = formula->width * scale;
    image.height = formula->height * scale;
    image.baseline = formula->baseline * scale;
    image.formula = std::move(formula->picture);
    image.display = display;
    run.add_placeholder(style, std::move(image));
}

void ParagraphBuilder::visit_inline(const NodeView& node, const textlayout::TextStyle& style,
                                    InlineRun& run) {
    auto recurse = [&](const textlayout::TextStyle& child_style) {
        for (const NodeView& child : node.children()) {
            visit_inline(child, child_style, run);
        }
    };
    auto with_slant = [](const textlayout::TextStyle& base, int weight, SkFontStyle::Slant slant) {
        textlayout::TextStyle out = base;
        out.setFontStyle(SkFontStyle(weight, SkFontStyle::kNormal_Width, slant));
        return out;
    };

    switch (node.type()) {
        case VMD_NODE_TEXT:
            if (run.in_code || node.text().find(':') == std::string_view::npos) {
                run.add(node.text(), style);
            } else {
                run.add(with_emoji(node.text()), style);
            }
            return;

        case VMD_NODE_EMPHASIS:
            recurse(with_slant(style, style.getFontStyle().weight(), SkFontStyle::kItalic_Slant));
            return;

        case VMD_NODE_STRONG:
            recurse(with_slant(style, SkFontStyle::kBold_Weight, style.getFontStyle().slant()));
            return;

        case VMD_NODE_STRIKETHROUGH: {
            textlayout::TextStyle out = style;
            out.setColor(theme_->quote_color);
            out.setDecoration(static_cast<textlayout::TextDecoration>(out.getDecorationType() |
                                                                      textlayout::kLineThrough));
            out.setDecorationColor(theme_->quote_color);
            recurse(out);
            return;
        }

        case VMD_NODE_CODE_SPAN: {
            textlayout::TextStyle out = style;
            out.setFontFamilies({SkString(theme_->monospace_font_family.c_str())});
            out.setColor(theme_->code_text_color);
            SkPaint background;
            background.setColor(theme_->code_background_color);
            out.setBackgroundColor(background);
            const bool outer = std::exchange(run.in_code, true);
            recurse(out);
            run.in_code = outer;
            return;
        }

        case VMD_NODE_LINK: {
            textlayout::TextStyle out = style;
            out.setColor(theme_->link_color);
            out.setDecoration(static_cast<textlayout::TextDecoration>(out.getDecorationType() |
                                                                      textlayout::kUnderline));
            out.setDecorationColor(theme_->link_color);
            const size_t start = run.units;
            const std::string previous = std::exchange(run.current_link, std::string(node.text()));
            recurse(out);
            if (run.units > start && !node.text().empty()) {
                run.links.push_back({start, run.units, std::string(node.text())});
            }
            run.current_link = previous;
            return;
        }

        case VMD_NODE_IMAGE: {
            ImageRequest request{std::string(node.text()), {}};
            collect_text(node, request.alt);
            add_image(request, style, run);
            return;
        }

        case VMD_NODE_MATH: {
            std::string tex;
            collect_text(node, tex);
            add_math(tex, (node.flags() & VMD_FLAG_DISPLAY) != 0, style, run);
            return;
        }

        case VMD_NODE_HTML_INLINE:
            for (const html::Token& token : html::tokenize(node.text())) {
                if (token.kind != html::Token::Kind::Text) {
                    apply_inline_tag(token, style, run);
                }
            }
            return;

        default:
            recurse(style);
            return;
    }
}

// Headings (looked up by name), HTML (it carries alignment) and anything with
// images are always built.
bool ParagraphBuilder::defer(const NodeView& node, const Context& ctx) {
    const VmdNodeType type = node.type();
    if (type != VMD_NODE_PARAGRAPH && type != VMD_NODE_CODE_BLOCK && type != VMD_NODE_TABLE &&
        (type != VMD_NODE_HEADING || !plain_heading(node))) {
        return false;
    }
    if (type == VMD_NODE_TABLE && node.children().empty()) {
        return false;
    }
    if (type != VMD_NODE_CODE_BLOCK && has_image(node)) {
        return false;
    }
    push_deferred(type, ctx, {{node}, false, ctx, align_stack_});
    if (type == VMD_NODE_HEADING) {
        blocks_.back().heading_level = node.detail();
        collect_text(node, blocks_.back().text);
        deferred_.back().has_text = true;
    }
    return true;
}

void ParagraphBuilder::push_deferred(VmdNodeType type, const Context& ctx, Deferred deferred) {
    ParagraphBlock block = make_block(type, ctx);
    block.source = static_cast<int>(deferred_.size());
    deferred_.push_back(std::move(deferred));
    block.height = estimate_height(deferred_.back(), block.width);
    blocks_.push_back(std::move(block));
}

// Cheap estimate; corrected when the block is built.
float ParagraphBuilder::estimate_height(const Deferred& deferred, float width) const {
    const float font = theme_copy_.base_font_size;
    const float line = font * theme_copy_.line_height_multiplier;
    const VmdNodeType type = deferred.nodes.front().type();
    if (type == VMD_NODE_TABLE) {
        return static_cast<float>(deferred.nodes.front().children().size()) *
               ((line * 0.9F) + (2.0F * kCellPadY));
    }
    std::string text;
    for (const NodeView& node : deferred.nodes) {
        collect_text(node, text);
    }
    if (type == VMD_NODE_CODE_BLOCK) {
        const auto lines = std::max<std::ptrdiff_t>(std::ranges::count(text, '\n'), 1);
        return (static_cast<float>(lines) * line * 0.9F) + (2.0F * kCodePad);
    }
    const float scale = type == VMD_NODE_HEADING
                            ? theme_copy_.heading_scale(deferred.nodes.front().detail())
                            : 1.0F;
    const float lines =
        std::max(1.0F, std::ceil(static_cast<float>(text.size()) * font * scale * 0.48F / width));
    return lines * line * scale;
}

bool ParagraphBuilder::materialize(size_t index) {
    if (blocks_[index].source < 0 || blocks_[index].ready()) {
        return false;
    }
    Deferred& deferred = deferred_[static_cast<size_t>(blocks_[index].source)];

    // The normal construction is reused on an empty list.
    std::vector<ParagraphBlock> all = std::move(blocks_);
    blocks_.clear();
    const auto align = std::exchange(align_stack_, deferred.align);
    const bool follow = images_follow_width_;
    const float floor = min_reflow_width_;
    const Theme* previous = std::exchange(theme_, &theme_copy_);
    materializing_ = true;
    if (deferred.inline_run) {
        collect_children(deferred.nodes, deferred.context);
    } else {
        collect_block(deferred.nodes.front(), deferred.context);
    }
    materializing_ = false;
    theme_ = previous;
    images_follow_width_ = follow;
    min_reflow_width_ = floor;
    align_stack_ = align;
    std::vector<ParagraphBlock> built = std::move(blocks_);
    blocks_ = std::move(all);

    ParagraphBlock& stub = blocks_[index];
    if (built.empty()) {
        stub.source = -1;
        stub.height = 0.0F;
        return true;
    }
    deferred.has_text = true;
    ParagraphBlock& block = built.front();
    // What the container provides (list marker) is kept.
    block.type = stub.type;
    block.source = stub.source;
    block.quote_colors = stub.quote_colors;
    block.quote_ids = stub.quote_ids;
    block.marker = stub.marker;
    block.marker_paragraph = std::move(stub.marker_paragraph);
    block.list_depth = stub.list_depth;
    block.list_ordered = stub.list_ordered;
    block.list_number = stub.list_number;
    block.top = stub.top;
    stub = std::move(block);
    return true;
}

// Releases the heavy data and keeps height and text.
void ParagraphBuilder::release(size_t index) {
    ParagraphBlock& block = blocks_[index];
    block.paragraph.reset();
    block.diagram.reset();
    block.table_rows.clear();
    block.column_widths.clear();
    block.links.clear();
    block.images.clear();
}

float ParagraphBuilder::ensure(float offset, float viewport) {
    if (!lazy_ || blocks_.empty()) {
        return offset;
    }
    const ScrollAnchor anchor = capture_anchor(blocks_, offset);
    // Each pass may shorten blocks and let others come into view.
    for (int pass = 0; pass < 8; ++pass) {
        const float top = std::min(offset, std::max(content_height_ - viewport, 0.0F));
        bool changed = false;
        for (size_t i = first_block_below(blocks_, top - viewport);
             i < blocks_.size() && blocks_[i].top < top + (2.0F * viewport); ++i) {
            changed = materialize(i) || changed;
        }
        if (!changed) {
            break;
        }
        place_blocks();
        offset = anchor_offset(blocks_, anchor);
    }
    // Whatever is several screens away is released.
    for (size_t i = 0; i < blocks_.size(); ++i) {
        const ParagraphBlock& block = blocks_[i];
        if (block.source >= 0 && block.ready() &&
            (block.top + block.height < offset - (6.0F * viewport) ||
             block.top > offset + (7.0F * viewport))) {
            release(i);
        }
    }
    return offset;
}

void ParagraphBuilder::ensure_text(size_t first, size_t last) {
    for (size_t i = first; i <= last && i < blocks_.size(); ++i) {
        const int source = blocks_[i].source;
        if (source < 0 || deferred_[static_cast<size_t>(source)].has_text) {
            continue;
        }
        const float height = blocks_[i].height;
        if (materialize(i)) {
            release(i);
            blocks_[i].height = height;
        }
    }
}

size_t ParagraphBuilder::ready_blocks() const {
    return static_cast<size_t>(std::ranges::count_if(blocks_, &ParagraphBlock::ready));
}

void ParagraphBuilder::place_blocks() {
    float y = kMarginTop;
    bool first = true;
    for (ParagraphBlock& block : blocks_) {
        float after = 14.0F;
        if (block.heading_level > 0 && !first) {
            y += block.heading_level <= 2 ? 16.0F : 8.0F;
        }
        first = false;
        block.top = y;

        // Not built: keep the estimated or last measured height.
        if (block.type == VMD_NODE_THEMATIC_BREAK) {
            block.height = 17.0F;
        } else if (!block.table_rows.empty()) {
            block.height = 0.0F;
            for (const auto& row : block.table_rows) {
                block.height += row.height;
            }
        } else if (block.diagram) {
            const float scale =
                std::min(1.0F, (block.width - (2.0F * kDiagramPad)) / block.diagram_width);
            block.height = (block.diagram_height * scale) + (2.0F * kDiagramPad);
        } else if (block.paragraph) {
            const float pad = block.type == VMD_NODE_CODE_BLOCK ? 2.0F * kCodePad : 0.0F;
            block.height = block.paragraph->getHeight() + pad;
        }

        if (block.heading_level == 1 || block.heading_level == 2) {
            after = 20.0F;
        } else if (block.list_depth > 0 || block.type == VMD_NODE_LIST_ITEM) {
            after = 6.0F;
        }
        y += block.height + after;
    }
    content_height_ = y + kMarginTop;
}

int ParagraphBuilder::find_heading(std::string_view slug) const {
    for (size_t i = 0; i < blocks_.size(); ++i) {
        if (blocks_[i].heading_level > 0 && heading_slug(blocks_[i].text) == slug) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

}  // namespace vellum::render
