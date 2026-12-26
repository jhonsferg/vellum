// SPDX-License-Identifier: MIT
#include "render/document_renderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>

#include "editor/preprocess.h"
#include "editor/utf8.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkImage.h"
#include "include/core/SkPaint.h"
#include "include/core/SkRRect.h"
#include "include/core/SkString.h"
#include "modules/skparagraph/include/DartTypes.h"
#include "modules/skparagraph/include/Metrics.h"
#include "modules/skparagraph/include/ParagraphBuilder.h"
#include "modules/skparagraph/include/ParagraphStyle.h"
#include "modules/skparagraph/include/TextStyle.h"
#include "render/fonts.h"
#include "render/image_store.h"
#include "render/math/math.h"
#include "render/scrolling.h"

namespace vellum::render {

namespace textlayout = skia::textlayout;
namespace utf8 = vellum::editor::utf8;

namespace {

constexpr float kMarginTop = 24.0F;
constexpr float kCodePad = 12.0F;
constexpr float kDiagramPad = 16.0F;
constexpr float kCellPadX = 10.0F;
constexpr float kCellPadY = 6.0F;

SkPaint fill(SkColor color) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(color);
    return paint;
}

SkPaint stroke(SkColor color, float width) {
    SkPaint paint = fill(color);
    paint.setStyle(SkPaint::kStroke_Style);
    paint.setStrokeWidth(width);
    return paint;
}

// Origin of the text of a block in document coordinates.
SkPoint text_origin(const ParagraphBlock& block, const Theme& theme) {
    const float x = theme.margin_x + block.indent_x;
    if (block.type == VMD_NODE_CODE_BLOCK) {
        return {x + kCodePad, block.top + kCodePad};
    }
    return {x, block.top};
}

std::vector<textlayout::TextBox> boxes(textlayout::Paragraph& paragraph, size_t from, size_t to) {
    return paragraph.getRectsForRange(static_cast<unsigned>(from), static_cast<unsigned>(to),
                                      textlayout::RectHeightStyle::kMax,
                                      textlayout::RectWidthStyle::kTight);
}

bool in_links(textlayout::Paragraph& paragraph, const std::vector<ParagraphBlock::LinkRange>& links,
              float x, float y, std::string& url) {
    for (const auto& link : links) {
        for (const auto& box : boxes(paragraph, link.glyph_start, link.glyph_end)) {
            if (box.rect.contains(x, y)) {
                url = link.url;
                return true;
            }
        }
    }
    return false;
}

// Paints a paragraph and, in its placeholders, the inline images.
void paint_rich(SkCanvas* canvas, textlayout::Paragraph& paragraph,
                const std::vector<ParagraphBlock::InlineImage>& images, float x, float y) {
    paragraph.paint(canvas, x, y);
    if (images.empty()) {
        return;
    }
    const auto places = paragraph.getRectsForPlaceholders();
    const SkSamplingOptions sampling(SkFilterMode::kLinear, SkMipmapMode::kLinear);
    for (size_t i = 0; i < images.size() && i < places.size(); ++i) {
        const SkRect place = places[i].rect.makeOffset(x, y);
        if (images[i].formula) {
            canvas->save();
            canvas->translate(place.left(), place.top());
            const float natural = images[i].formula->cullRect().width();
            canvas->scale(place.width() / natural, place.width() / natural);
            canvas->drawPicture(images[i].formula);
            canvas->restore();
        } else {
            canvas->drawImageRect(images[i].image, place, sampling, nullptr);
        }
    }
}

// Returns the selection with the start before the end.
SelectionInfo normalized(SelectionInfo s) {
    if (s.start_block > s.end_block ||
        (s.start_block == s.end_block && s.start_glyph > s.end_glyph)) {
        std::swap(s.start_block, s.end_block);
        std::swap(s.start_glyph, s.end_glyph);
    }
    return s;
}

// Selected range (UTF-16) of block `i`.
std::pair<size_t, size_t> selected_range(const SelectionInfo& s, int i, const std::string& text) {
    const size_t length = utf8::utf16_length(text);
    const size_t from = i == s.start_block ? std::min(s.start_glyph, length) : 0;
    const size_t to = i == s.end_block ? std::min(s.end_glyph, length) : length;
    return {from, std::max(from, to)};
}

}  // namespace

namespace {

// Highlights the matches of a block.
void paint_matches(SkCanvas* canvas, const ParagraphBlock& block, int index, const Theme& theme,
                   const std::vector<TextMatch>& matches, size_t current) {
    auto it = std::lower_bound(matches.begin(), matches.end(), index,
                               [](const TextMatch& m, int i) { return m.block < i; });
    for (; it != matches.end() && it->block == index; ++it) {
        const SkPaint paint =
            fill(static_cast<size_t>(it - matches.begin()) == current ? theme.find_current_color
                                                                      : theme.find_color);
        const float left = theme.margin_x + block.indent_x;
        auto in = [&](textlayout::Paragraph& paragraph, std::string_view text, size_t from,
                      size_t to, float x, float y) {
            for (const auto& box : boxes(paragraph, utf8::utf16_length(text.substr(0, from)),
                                         utf8::utf16_length(text.substr(0, to)))) {
                canvas->drawRect(box.rect.makeOffset(x, y), paint);
            }
        };
        if (block.type == VMD_NODE_TABLE) {
            // The text of the block is its cells separated by tab or newline.
            size_t base = 0;
            float y = block.top;
            for (const auto& row : block.table_rows) {
                float x = left;
                for (size_t c = 0; c < row.cells.size(); ++c) {
                    const auto& cell = row.cells[c];
                    if (it->start >= base && it->end <= base + cell.text.size()) {
                        in(*cell.paragraph, cell.text, it->start - base, it->end - base,
                           x + kCellPadX, y + kCellPadY);
                    }
                    base += cell.text.size() + 1;
                    x += block.column_widths[c];
                }
                y += row.height;
            }
        } else if (block.paragraph) {
            const SkPoint origin = text_origin(block, theme);
            in(*block.paragraph, block.text, std::min(it->start, block.text.size()),
               std::min(it->end, block.text.size()), origin.x(), origin.y());
        } else {
            // Diagram: the match is in its code; the whole diagram is marked.
            canvas->drawRect(SkRect::MakeXYWH(left, block.top, block.width, block.height), paint);
        }
    }
}

}  // namespace

void DocumentRenderer::draw_preview(SkCanvas* canvas, const ParagraphBuilder& paragraphs,
                                    const Theme& theme, float scroll_offset, float viewport_height,
                                    const SelectionInfo& selection,
                                    const std::vector<TextMatch>* matches, size_t current) {
    const SelectionInfo sel = normalized(selection);
    const auto& blocks = paragraphs.blocks();

    canvas->save();
    canvas->translate(0.0F, -scroll_offset);

    // Only what is visible is painted (with a margin for borders and bars).
    for (size_t i = first_block_below(blocks, scroll_offset - 40.0F); i < blocks.size(); ++i) {
        const ParagraphBlock& block = blocks[i];
        if (block.top - 40.0F > scroll_offset + viewport_height) {
            break;
        }

        const float left = theme.margin_x + block.indent_x;
        const bool selected = sel.active && std::cmp_greater_equal(i, sel.start_block) &&
                              std::cmp_less_equal(i, sel.end_block);

        // Quote bars, continuous up to the next block of the same quote.
        for (size_t b = 0; b < block.quote_bars.size(); ++b) {
            float bottom = block.top + block.height;
            if (i + 1 < blocks.size() && blocks[i + 1].quote_bars.size() > b &&
                blocks[i + 1].quote_bars[b] == block.quote_bars[b] &&
                blocks[i + 1].quote_ids[b] == block.quote_ids[b]) {
                bottom = blocks[i + 1].top;
            }
            canvas->drawRect(SkRect::MakeLTRB(theme.margin_x + block.quote_bars[b], block.top,
                                              theme.margin_x + block.quote_bars[b] + 3.0F, bottom),
                             fill(b < block.quote_colors.size() && block.quote_colors[b] != 0
                                      ? block.quote_colors[b]
                                      : theme.chrome_accent_color));
        }

        // List marker.
        const float middle = block.top +
                             (theme.base_font_size * theme.line_height_multiplier * 0.5F) +
                             (block.type == VMD_NODE_CODE_BLOCK ? kCodePad : 0.0F);
        if (block.marker == ListMarker::Bullet) {
            const float x = left - 13.0F;
            if (block.list_depth % 3 == 0) {
                canvas->drawCircle(x, middle, 3.5F, fill(theme.list_marker_color));
            } else if (block.list_depth % 3 == 1) {
                canvas->drawCircle(x, middle, 3.0F, stroke(theme.list_marker_color, 1.5F));
            } else {
                canvas->drawRect(SkRect::MakeXYWH(x - 3.0F, middle - 3.0F, 6.0F, 6.0F),
                                 fill(theme.list_marker_color));
            }
        } else if (block.marker == ListMarker::Number && block.marker_paragraph) {
            block.marker_paragraph->paint(
                canvas, left - 8.0F - block.marker_paragraph->getMaxWidth(), block.top);
        } else if (block.marker == ListMarker::TaskOpen || block.marker == ListMarker::TaskDone) {
            const SkRect box = SkRect::MakeXYWH(left - 21.0F, middle - 7.0F, 14.0F, 14.0F);
            if (block.marker == ListMarker::TaskDone) {
                canvas->drawRoundRect(box, 3.0F, 3.0F, fill(theme.list_marker_color));
                const SkPaint tick = stroke(theme.background_color, 2.0F);
                canvas->drawLine(box.left() + 3.0F, middle, box.left() + 6.0F, middle + 3.0F, tick);
                canvas->drawLine(box.left() + 6.0F, middle + 3.0F, box.left() + 11.0F,
                                 middle - 3.0F, tick);
            } else {
                canvas->drawRoundRect(box, 3.0F, 3.0F, stroke(theme.quote_color, 1.5F));
            }
        }

        if (!block.ready()) {
            continue;  // lazy: not built yet
        }

        if (block.type == VMD_NODE_THEMATIC_BREAK) {
            const float y = block.top + (block.height * 0.5F);
            canvas->drawRect(SkRect::MakeLTRB(left, y - 1.0F, left + block.width, y + 1.0F),
                             fill(theme.rule_color));
            if (selected) {
                canvas->drawRect(SkRect::MakeXYWH(left, block.top, block.width, block.height),
                                 fill(theme.selection_color));
            }
            continue;
        }

        if (block.type == VMD_NODE_TABLE) {
            float table_width = 0.0F;
            for (float w : block.column_widths) {
                table_width += w;
            }
            float y = block.top;
            for (size_t r = 0; r < block.table_rows.size(); ++r) {
                const auto& row = block.table_rows[r];
                const SkRect area = SkRect::MakeXYWH(left, y, table_width, row.height);
                if (r == 0) {
                    canvas->drawRect(area, fill(theme.table_header_color));
                } else if (r % 2 == 0) {
                    canvas->drawRect(area, fill(theme.table_stripe_color));
                }
                float x = left;
                for (size_t c = 0; c < block.column_widths.size(); ++c) {
                    canvas->drawRect(SkRect::MakeXYWH(x, y, block.column_widths[c], row.height),
                                     stroke(theme.chrome_border_color, 1.0F));
                    if (c < row.cells.size()) {
                        paint_rich(canvas, *row.cells[c].paragraph, row.cells[c].images,
                                   x + kCellPadX, y + kCellPadY);
                    }
                    x += block.column_widths[c];
                }
                y += row.height;
            }
            if (selected) {
                canvas->drawRect(SkRect::MakeXYWH(left, block.top, table_width, block.height),
                                 fill(theme.selection_color));
            }
            continue;
        }

        if (block.type == VMD_NODE_CODE_BLOCK) {
            const SkRect area = SkRect::MakeXYWH(left, block.top, block.width, block.height);
            canvas->drawRoundRect(area, 6.0F, 6.0F, fill(theme.code_block_color));
            canvas->drawRoundRect(area, 6.0F, 6.0F, stroke(theme.chrome_border_color, 1.0F));
        }

        if (block.diagram) {
            const float scale =
                std::min(1.0F, (block.width - (2.0F * kDiagramPad)) / block.diagram_width);
            canvas->save();
            canvas->translate(left + ((block.width - (block.diagram_width * scale)) * 0.5F),
                              block.top + kDiagramPad);
            canvas->scale(scale, scale);
            canvas->drawPicture(block.diagram);
            canvas->restore();
            if (selected) {
                canvas->drawRect(SkRect::MakeXYWH(left, block.top, block.width, block.height),
                                 fill(theme.selection_color));
            }
            continue;
        }

        const SkPoint origin = text_origin(block, theme);
        paint_rich(canvas, *block.paragraph, block.images, origin.x(), origin.y());

        // Language label, top right.
        if (block.type == VMD_NODE_CODE_BLOCK && !block.code_language.empty()) {
            const SkFont font = ui_font(11.0F);
            const std::string& label = block.code_language;
            const float width = font.measureText(label.data(), label.size(), SkTextEncoding::kUTF8);
            canvas->drawSimpleText(label.data(), label.size(), SkTextEncoding::kUTF8,
                                   left + block.width - 8.0F - width, block.top + 15.0F, font,
                                   fill(theme.quote_color));
        }

        if (block.heading_level == 1 || block.heading_level == 2) {
            const float y = block.top + block.height + 8.0F;
            canvas->drawLine(left, y, left + block.width, y,
                             stroke(theme.chrome_border_color, 1.0F));
        }

        if (selected) {
            const auto [from, to] = selected_range(sel, static_cast<int>(i), block.text);
            for (const auto& box : boxes(*block.paragraph, from, to)) {
                canvas->drawRect(box.rect.makeOffset(origin.x(), origin.y()),
                                 fill(theme.selection_color));
            }
        }
    }
    // On top of everything: code and table backgrounds must not cover them.
    if (matches != nullptr) {
        for (size_t i = first_block_below(blocks, scroll_offset - 40.0F);
             i < blocks.size() && blocks[i].top <= scroll_offset + viewport_height; ++i) {
            if (blocks[i].ready()) {
                paint_matches(canvas, blocks[i], static_cast<int>(i), theme, *matches, current);
            }
        }
    }
    canvas->restore();
}

TextPosition DocumentRenderer::hit_test(const ParagraphBuilder& paragraphs, const Theme& theme,
                                        float x, float y) {
    const auto& blocks = paragraphs.blocks();
    if (blocks.empty()) {
        return {};
    }
    // First block whose bottom edge is below the point.
    const size_t i = std::min(first_block_below(blocks, y), blocks.size() - 1);
    const ParagraphBlock& block = blocks[i];
    TextPosition position{static_cast<int>(i), 0};
    if (y < block.top) {
        return position;
    }
    if (y >= block.top + block.height) {
        position.glyph = utf8::utf16_length(block.text);
    } else if (block.paragraph && block.type != VMD_NODE_TABLE) {
        const SkPoint origin = text_origin(block, theme);
        const auto at =
            block.paragraph->getGlyphPositionAtCoordinate(x - origin.x(), y - origin.y());
        position.glyph = static_cast<size_t>(std::max(at.position, 0));
    } else {
        // Tables are selected as a whole.
        position.glyph = y < block.top + (block.height * 0.5F) ? 0 : utf8::utf16_length(block.text);
    }
    return position;
}

std::string DocumentRenderer::link_at(const ParagraphBuilder& paragraphs, const Theme& theme,
                                      float x, float y) {
    std::string url;
    const auto& blocks = paragraphs.blocks();
    if (const size_t i = first_block_below(blocks, y); i < blocks.size() && y >= blocks[i].top) {
        const ParagraphBlock& block = blocks[i];
        const float left = theme.margin_x + block.indent_x;
        if (block.type == VMD_NODE_TABLE) {
            float row_top = block.top;
            for (const auto& row : block.table_rows) {
                float cell_left = left;
                for (size_t c = 0; c < row.cells.size(); ++c) {
                    if (in_links(*row.cells[c].paragraph, row.cells[c].links,
                                 x - cell_left - kCellPadX, y - row_top - kCellPadY, url)) {
                        return url;
                    }
                    cell_left += block.column_widths[c];
                }
                row_top += row.height;
            }
        } else if (block.paragraph) {
            const SkPoint origin = text_origin(block, theme);
            if (in_links(*block.paragraph, block.links, x - origin.x(), y - origin.y(), url)) {
                return url;
            }
        }
    }
    return url;
}

std::string DocumentRenderer::selected_text(const ParagraphBuilder& paragraphs,
                                            const SelectionInfo& selection) {
    if (!selection.active) {
        return {};
    }
    const SelectionInfo sel = normalized(selection);
    const auto& blocks = paragraphs.blocks();
    std::string result;
    for (int i = std::max(sel.start_block, 0);
         i <= sel.end_block && std::cmp_less(i, blocks.size()); ++i) {
        const std::string& text = blocks[static_cast<size_t>(i)].text;
        const auto [from, to] = selected_range(sel, i, text);
        const size_t begin = utf8::byte_offset(text, from);
        const size_t end = utf8::byte_offset(text, to);
        if (!result.empty() && result.back() != '\n') {
            result.push_back('\n');
        }
        const auto& images = blocks[static_cast<size_t>(i)].images;
        const std::string_view mark = "\xEF\xBF\xBC";
        size_t image = 0;
        for (size_t at = 0; at < end;) {
            const bool object = text.compare(at, mark.size(), mark) == 0;
            const size_t next = object ? at + mark.size() : utf8::next(text, at);
            if (at >= begin) {
                if (object && image < images.size() && images[image].formula) {
                    result += images[image].alt;
                } else {
                    result.append(text, at, next - at);
                }
            }
            image += object ? 1 : 0;
            at = next;
        }
    }
    return result;
}

// The editor has one paragraph per logical line: typing only reshapes the lines
// that change. Of lines far from the screen only the height is kept; their
// paragraph is rebuilt if needed again, so that memory does not grow with the
// size of the document.
namespace {

// Columns a line takes in the editor font; nothing if it holds something that
// is not fixed width (tabs, CJK, emoji…) and has to be measured.
std::optional<size_t> fixed_columns(std::string_view line) {
    size_t columns = 0;
    for (size_t i = 0; i < line.size(); ++columns) {
        const auto lead = static_cast<unsigned char>(line[i]);
        if (lead >= 0x20 && lead < 0x7F) {
            ++i;
            continue;
        }
        const size_t length = (lead & 0xE0U) == 0xC0U ? 2 : (lead & 0xF0U) == 0xE0U ? 3 : 0;
        if (length == 0 || i + length > line.size()) {
            return std::nullopt;
        }
        unsigned code = lead & (length == 2 ? 0x1FU : 0x0FU);
        for (size_t k = 1; k < length; ++k) {
            code = (code << 6) | (static_cast<unsigned char>(line[i + k]) & 0x3FU);
        }
        // Accented Latin, dashes and typographic quotes, and box drawing.
        const bool known = (code >= 0xA0 && code < 0x250) || (code >= 0x2013 && code <= 0x2026) ||
                           (code >= 0x2500 && code <= 0x257F);
        if (!known || code == 0xAD) {
            return std::nullopt;
        }
        i += length;
    }
    return columns;
}

// The wavy underline of misspellings.
void wavy_line(SkCanvas* canvas, const SkRect& box) {
    SkPaint paint;
    paint.setAntiAlias(true);
    paint.setColor(SkColorSetRGB(0xF1, 0x4C, 0x4C));
    paint.setStrokeWidth(1.0F);
    const float y = box.bottom() - 2.0F;
    float up = -1.5F;
    for (float x = box.left(); x < box.right(); x += 3.0F) {
        canvas->drawLine(x, y - up, std::min(x + 3.0F, box.right()), y + up, paint);
        up = -up;
    }
}

}  // namespace

namespace {

// Lines that keep the fixed-width font in live view: code and tables.
bool is_code(std::string_view line, const MarkdownState& state) {
    int depth = 0;
    const std::string_view body = line.substr(quote_prefix(line, 8, depth));
    const size_t indent = body.find_first_not_of(" \t");
    return state.fence != '\0' || (indent != std::string_view::npos &&
                                   (body[indent] == '|' || body.substr(indent).starts_with("```") ||
                                    body.substr(indent).starts_with("~~~")));
}

// Widths of the proportional font, to know without layout that a line fits.
struct Widths {
    std::array<float, 128> ascii{};
    float wide = 0.0F;

    explicit Widths(const Theme& theme) {
        const SkFont font =
            family_font(theme.proportional_font_family, theme.editor_font_size() * 1.08F);
        for (int c = 32; c < 127; ++c) {
            const char letter = static_cast<char>(c);
            ascii[static_cast<size_t>(c)] = font.measureText(&letter, 1, SkTextEncoding::kUTF8);
        }
        wide = font.measureText("W", 1, SkTextEncoding::kUTF8);
    }

    // With a margin for bold. false if it cannot be guaranteed.
    [[nodiscard]] bool fits(std::string_view line, float width) const {
        float total = 0.0F;
        for (size_t i = 0; i < line.size() && total < width; ++i) {
            const auto c = static_cast<unsigned char>(line[i]);
            if (c >= 32 && c < 127) {
                total += ascii[c];
            } else if (c >= 0xC2 && c <= 0xC9 && i + 1 < line.size()) {  // accented Latin
                total += wide;
                ++i;
            } else {
                return false;  // tabs and other scripts: lay it out
            }
        }
        return total * 1.12F < width;
    }
};

}  // namespace

DocumentRenderer::Shaped DocumentRenderer::make_line(const Theme& theme, std::string_view content,
                                                     const MarkdownState& state, bool first_line,
                                                     bool hide, bool after_blank,
                                                     const InlineSpans* joined) const {
    textlayout::TextStyle style;
    style.setColor(theme.text_color);
    style.setFontFamilies({SkString(theme.monospace_font_family.c_str())});
    style.setFontSize(theme.editor_font_size());
    style.setHeight(theme.editor_line_factor());
    style.setHeightOverride(true);
    style.setHalfLeading(true);
    // No ligatures, as in code editors: what is written is what is seen.
    style.addFontFeature(SkString("liga"), 0);
    style.addFontFeature(SkString("calt"), 0);
    // In live view prose uses the proportional font and headings grow, with or
    // without the cursor, so that the line does not jump on entering it.
    if (live_ && !is_code(content, state)) {
        style.setFontFamilies({SkString(theme.proportional_font_family.c_str())});
        constexpr float kSizes[] = {1.0F, 1.8F, 1.5F, 1.3F, 1.15F, 1.05F, 1.0F};
        style.setFontSize(theme.editor_font_size() *
                          kSizes[static_cast<size_t>(heading_level(content, state))] * 1.08F);
    }
    textlayout::ParagraphStyle paragraph_style;
    paragraph_style.setTextStyle(style);
    const bool prose = hide && !is_code(content, state);
    // Code lines also lose markers: their fences and quote marks.
    LiveLine formatted =
        hide ? live_line(content, state, first_line, after_blank, {&links_, joined}) : LiveLine{};
    Shaped shaped;
    // Images and formulas that can be drawn; the others stay as written.
    std::vector<size_t> object_at;  // byte in the line
    for (const LiveObject& object : formatted.objects) {
        has_objects_ = true;
        ParagraphBlock::InlineImage image;
        const float room = std::max(edit_width_, 1.0F);
        if (object.formula) {
            const float size = style.getFontSize() * (object.display ? 1.15F : 1.05F);
            auto formula =
                math::build(object.text, size,
                            formatted.heading > 0 ? theme.md_heading_color : theme.text_color,
                            object.display, room);
            if (formula) {
                const float scale = std::min(1.0F, room / formula->width);
                image.width = formula->width * scale;
                image.height = formula->height * scale;
                image.baseline = formula->baseline * scale;
                image.formula = std::move(formula->picture);
            }
        } else {
            const ImageResult result = ImageStore::instance().get(object.text, base_dir_, room);
            if (result.state == ImageState::Ready) {
                image.image = result.image;
                image.width = result.width;
                image.height = result.height;
                // <img> may ask for a size; with one side, the other keeps the shape.
                if ((object.width > 0.0F || object.height > 0.0F) && result.width > 0.0F &&
                    result.height > 0.0F) {
                    const float ratio = result.height / result.width;
                    const float wanted = object.width > 0.0F ? object.width : object.height / ratio;
                    image.width = std::min(wanted, room);
                    image.height = object.width > 0.0F && object.height > 0.0F
                                       ? object.height * image.width / wanted
                                       : image.width * ratio;
                }
            }
        }
        if (image.image || image.formula) {
            object_at.push_back(object.offset);
            shaped.images.push_back(std::move(image));
        } else {
            std::erase_if(formatted.marks,
                          [&](const HiddenMark& mark) { return mark.start == object.offset; });
        }
    }
    const std::vector<HiddenMark>& gone = formatted.marks;
    const std::string visible = shown_text(content, gone);

    const auto styled = [&](const MarkdownSpan& span) {
        textlayout::TextStyle out = style;
        const auto bold = [&] { out.setFontStyle(SkFontStyle::Bold()); };
        switch (span.style) {
            case MarkdownStyle::Heading:
                out.setColor(theme.md_heading_color);
                bold();
                break;
            case MarkdownStyle::Marker:
                out.setColor(theme.md_marker_color);
                break;
            case MarkdownStyle::Bold:
                out.setColor(theme.md_bold_color);
                bold();
                break;
            case MarkdownStyle::Italic:
                out.setColor(theme.md_italic_color);
                out.setFontStyle(SkFontStyle::Italic());
                break;
            case MarkdownStyle::Code:
                out.setColor(theme.md_code_color);
                break;
            case MarkdownStyle::LinkText:
                out.setColor(theme.md_link_color);
                break;
            case MarkdownStyle::Url:
                out.setColor(theme.md_url_color);
                out.setDecoration(textlayout::kUnderline);
                out.setDecorationColor(theme.md_url_color);
                break;
            case MarkdownStyle::Quote:
                out.setColor(theme.md_quote_color);
                break;
            case MarkdownStyle::Html:
                out.setColor(theme.md_heading_color);
                break;
            case MarkdownStyle::Comment:
                out.setColor(theme.syntax_comment_color);
                break;
            case MarkdownStyle::Fence:
                out.setColor(theme.syntax_comment_color);
                break;
            case MarkdownStyle::Source:
                switch (span.syntax) {
                    case SyntaxTokenType::Keyword:
                        out.setColor(theme.syntax_keyword_color);
                        break;
                    case SyntaxTokenType::String:
                        out.setColor(theme.syntax_string_color);
                        break;
                    case SyntaxTokenType::Comment:
                        out.setColor(theme.syntax_comment_color);
                        break;
                    case SyntaxTokenType::Number:
                        out.setColor(theme.syntax_number_color);
                        break;
                    case SyntaxTokenType::Function:
                        out.setColor(theme.syntax_function_color);
                        break;
                    case SyntaxTokenType::Type:
                        out.setColor(theme.syntax_type_color);
                        break;
                    case SyntaxTokenType::Operator:
                        out.setColor(theme.syntax_operator_color);
                        break;
                    case SyntaxTokenType::Punctuation:
                        out.setColor(theme.syntax_punctuation_color);
                        break;
                    case SyntaxTokenType::Added:
                        out.setColor(theme.diff_added_color);
                        break;
                    case SyntaxTokenType::Removed:
                        out.setColor(theme.diff_removed_color);
                        break;
                    case SyntaxTokenType::Plain:
                        break;
                }
                break;
            case MarkdownStyle::Plain:
                break;
        }
        return out;
    };
    std::unique_ptr<textlayout::ParagraphBuilder> builder;
    size_t done = 0;
    size_t next_object = 0;
    // Adds what is shown in [from, to), with a placeholder for each object.
    const auto add = [&](size_t from, size_t to) {
        while (next_object < object_at.size()) {
            const size_t at = to_shown(object_at[next_object], gone);
            if (at >= to) {
                break;
            }
            if (at < from) {
                ++next_object;
                continue;
            }
            builder->addText(visible.data() + from, at - from);
            const ParagraphBlock::InlineImage& image = shaped.images[next_object++];
            builder->addPlaceholder(textlayout::PlaceholderStyle(
                image.width, image.height,
                image.formula ? textlayout::PlaceholderAlignment::kBaseline
                              : textlayout::PlaceholderAlignment::kMiddle,
                textlayout::TextBaseline::kAlphabetic, image.baseline));
            from = at + kLiveObjectMark.size();
        }
        if (to > from) {
            builder->addText(visible.data() + from, to - from);
        }
    };
    const auto plain = [&](size_t end) {
        if (end > done) {
            add(done, end);
        }
    };
    // Without the cursor, prose carries the nested format of the live view.
    const auto live_styled = [&](unsigned flags) {
        textlayout::TextStyle out = style;
        const bool bold = (flags & (kLiveBold | kLiveHeading)) != 0;
        const bool italic = (flags & (kLiveItalic | kLiveQuote)) != 0;
        out.setFontStyle(
            SkFontStyle(bold ? SkFontStyle::kBold_Weight : SkFontStyle::kNormal_Weight,
                        SkFontStyle::kNormal_Width,
                        italic ? SkFontStyle::kItalic_Slant : SkFontStyle::kUpright_Slant));
        if ((flags & kLiveHeading) != 0) {
            out.setColor(theme.md_heading_color);
        } else if ((flags & kLiveMarker) != 0) {
            out.setColor(theme.md_marker_color);
        } else if ((flags & kLiveLink) != 0) {
            out.setColor(theme.md_link_color);
        } else if ((flags & kLiveCode) != 0) {
            out.setColor(theme.md_code_color);
            out.setFontFamilies({SkString(theme.monospace_font_family.c_str())});
        } else if ((flags & kLiveQuote) != 0) {
            out.setColor(theme.md_quote_color);
        }
        int decoration = textlayout::kNoDecoration;
        if ((flags & kLiveStrike) != 0) {
            decoration |= textlayout::kLineThrough;
        }
        if ((flags & kLiveLink) != 0) {
            decoration |= textlayout::kUnderline;
        }
        out.setDecoration(static_cast<textlayout::TextDecoration>(decoration));
        out.setDecorationColor(out.getColor());
        if ((flags & kLiveBox) != 0) {
            out.setColor(SK_ColorTRANSPARENT);
        }
        return out;
    };
    const auto spans =
        prose ? std::vector<MarkdownSpan>{} : highlight_markdown(content, state, first_line);
    // Lays out what is shown in [begin, end).
    const auto build = [&](size_t begin, size_t end, float width) {
        builder = textlayout::ParagraphBuilder::make(paragraph_style, shared_font_collection(),
                                                     shared_unicode());
        done = begin;
        next_object = 0;
        for (const LiveStyle& span : formatted.styles) {
            const size_t from = std::max(to_shown(span.offset, gone), done);
            const size_t to = std::min(to_shown(span.offset + span.length, gone), end);
            if (to <= from) {
                continue;
            }
            plain(from);
            builder->pushStyle(live_styled(span.flags));
            add(from, to);
            builder->pop();
            done = to;
        }
        for (const MarkdownSpan& span : spans) {
            if (span.offset + span.length > content.size()) {
                continue;
            }
            const size_t from = std::max(to_shown(span.offset, gone), done);
            const size_t to = std::min(to_shown(span.offset + span.length, gone), end);
            if (to <= from) {
                continue;
            }
            plain(from);
            builder->pushStyle(styled(span));
            add(from, to);
            builder->pop();
            done = to;
        }
        plain(end);
        // Zero-width sentinel: gives empty lines their height.
        builder->addText("\xE2\x80\x8B", 3);
        auto paragraph = builder->Build();
        paragraph->layout(std::max(width, 1.0F));
        return paragraph;
    };
    const float width = std::max(edit_width_, 1.0F);
    shaped.paragraph = build(0, visible.size(), width);
    const size_t prefix = live_ && !is_code(content, state) && shaped.paragraph->lineNumber() > 1
                              ? to_shown(hanging_prefix(content), gone)
                              : 0;
    if (prefix > 0 && prefix < visible.size()) {
        auto head = build(0, prefix, width);
        const float indent = head->getMaxIntrinsicWidth();
        // Too deep a prefix would leave no room for the text.
        if (indent < width / 2.0F) {
            shaped.head_units = utf8::utf16_length(std::string_view(visible).substr(0, prefix));
            shaped.indent = indent;
            shaped.head = std::move(head);
            shaped.paragraph = build(prefix, visible.size(), width - indent);
        }
    }
    shaped.marks = std::move(formatted.marks);
    return shaped;
}

std::vector<SkRect> DocumentRenderer::line_boxes(const Shaped& shaped, size_t from, size_t to) {
    std::vector<SkRect> out;
    if (shaped.head && from < shaped.head_units) {
        for (const auto& box : boxes(*shaped.head, from, std::min(to, shaped.head_units))) {
            out.push_back(box.rect);
        }
    }
    const size_t base = shaped.head ? shaped.head_units : 0;
    if (to > base) {
        for (const auto& box : boxes(*shaped.paragraph, std::max(from, base) - base, to - base)) {
            out.push_back(box.rect.makeOffset(shaped.indent, 0.0F));
        }
    }
    return out;
}

textlayout::Paragraph& DocumentRenderer::line_paragraph(const Theme& theme, std::string_view text,
                                                        size_t index) {
    EditLine& line = edit_lines_[index];
    if (!line.shaped.paragraph) {
        line.shaped = make_line(theme, text.substr(line.start, line.length), line.state, index == 0,
                                hides(index), line.after_blank, line.joined.get());
    }
    return *line.shaped.paragraph;
}

bool DocumentRenderer::hides(size_t index) const {
    return live_ && (index < active_from_ || index > active_to_);
}

std::vector<HiddenMark> DocumentRenderer::hidden_in(size_t index) const {
    return hides(index) ? edit_lines_[index].shaped.marks : std::vector<HiddenMark>{};
}

size_t DocumentRenderer::unit_at(std::string_view text, size_t index, size_t offset) const {
    const EditLine& line = edit_lines_[index];
    const std::string_view content = text.substr(line.start, line.length);
    const std::vector<HiddenMark> gone = hidden_in(index);
    const std::string visible = shown_text(content, gone);
    return utf8::utf16_length(std::string_view(visible).substr(0, to_shown(offset, gone)));
}

// Rebuilds the lines whose look changes and repositions those below.
void DocumentRenderer::rebuild(const Theme& theme, std::string_view text, size_t from, size_t to) {
    for (size_t i = from; i <= to && i < edit_lines_.size(); ++i) {
        edit_lines_[i].shaped = {};
        if (drawn_as_block(i)) {
            const auto at = static_cast<size_t>(edit_lines_[i].block);
            edit_lines_[i].height = i == blocks_[at].first ? rendered_[at]->height : 0.0F;
        } else {
            edit_lines_[i].height = line_paragraph(theme, text, i).getHeight();
        }
    }
    for (size_t i = std::max<size_t>(from, 1); i < edit_lines_.size(); ++i) {
        edit_lines_[i].top = edit_lines_[i - 1].top + edit_lines_[i - 1].height;
    }
}

void DocumentRenderer::activate(const Theme& theme, std::string_view text, size_t from, size_t to) {
    if (!live_) {
        return;
    }
    // A block opens as a whole.
    if (const int block = edit_lines_[from].block; block >= 0) {
        from = blocks_[static_cast<size_t>(block)].first;
    }
    if (const int block = edit_lines_[to].block; block >= 0) {
        to = blocks_[static_cast<size_t>(block)].last;
    }
    if (from == active_from_ && to == active_to_) {
        return;
    }
    deactivate(theme);
    active_from_ = from;
    active_to_ = to;
    rebuild(theme, text, from, to);
}

std::shared_ptr<DocumentRenderer::Rendered> DocumentRenderer::render_block(
    const Theme& theme, float content_width, const std::string& source) const {
    auto rendered = std::make_shared<Rendered>();
    const auto document = vellum::mdcore::Document::parse(vellum::editor::preprocess(source));
    if (document) {
        rendered->layout.build(*document, theme, content_width, base_dir_);
    }
    const auto& blocks = rendered->layout.blocks();
    if (!blocks.empty()) {
        rendered->top = blocks.front().top;
        rendered->height = blocks.back().top + blocks.back().height - rendered->top + 16.0F;
    } else {
        rendered->height = theme.editor_line_height();
    }
    return rendered;
}

// Groups the lines into blocks and gives them the height of their drawing.
void DocumentRenderer::layout_blocks(const Theme& theme, float content_width,
                                     std::string_view text) {
    std::vector<std::string_view> views;
    views.reserve(edit_lines_.size());
    for (const EditLine& line : edit_lines_) {
        views.push_back(text.substr(line.start, line.length));
    }
    blocks_ = find_line_blocks(views);
    rendered_.clear();
    std::unordered_map<std::string, std::shared_ptr<Rendered>> used;
    for (size_t b = 0; b < blocks_.size(); ++b) {
        const size_t start = edit_lines_[blocks_[b].first].start;
        const EditLine& last = edit_lines_[blocks_[b].last];
        const std::string source =
            block_source(text.substr(start, last.start + last.length - start), blocks_[b]);
        const float indent = block_indent(theme, blocks_[b]);
        const std::string key = std::to_string(blocks_[b].indent) + '\n' + source;
        std::shared_ptr<Rendered>& entry = used[key];
        if (!entry) {
            const auto found = block_cache_.find(key);
            entry = found != block_cache_.end()
                        ? found->second
                        : render_block(theme, content_width - indent, source);
        }
        rendered_.push_back(entry);
        for (size_t i = blocks_[b].first; i <= blocks_[b].last; ++i) {
            edit_lines_[i].block = static_cast<int>(b);
            edit_lines_[i].height = i == blocks_[b].first ? entry->height : 0.0F;
        }
    }
    block_cache_ = std::move(used);
    float top = 0.0F;
    for (EditLine& line : edit_lines_) {
        line.top = top;
        top += line.height;
    }
}

std::optional<size_t> DocumentRenderer::task_box_at(const Theme& theme, float content_width,
                                                    std::string_view text, float x, float y) {
    layout_edit(theme, content_width, text);
    const size_t index = edit_line_at(y - kMarginTop);
    const EditLine& line = edit_lines_[index];
    if (!hides(index) || line.block >= 0) {
        return std::nullopt;
    }
    const LiveLine formatted =
        live_line(text.substr(line.start, line.length), line.state, index == 0, line.after_blank);
    if (formatted.box == std::string_view::npos) {
        return std::nullopt;
    }
    line_paragraph(theme, text, index);
    const size_t unit = unit_at(text, index, formatted.box - 3);  // the "- [" bullet
    for (const SkRect& box : line_boxes(line.shaped, unit, unit + 1)) {
        if (box.makeOutset(4.0F, 2.0F).contains(x - theme.margin_x, y - kMarginTop - line.top)) {
            return line.start + formatted.box;
        }
    }
    return std::nullopt;
}

void DocumentRenderer::deactivate(const Theme& theme) {
    const size_t from = active_from_;
    const size_t to = active_to_;
    active_from_ = 1;
    active_to_ = 0;
    if (from <= to) {
        rebuild(theme, edit_text_, from, to);
    }
}

void DocumentRenderer::layout_edit(const Theme& theme, float content_width, std::string_view text) {
    const bool same_width = edit_width_ == content_width;
    if (same_width && !edit_lines_.empty() && edit_text_ == text) {
        return;
    }
    deactivate(theme);         // what is stored and reused is the look without the cursor
    std::vector<float> known;  // heights already measured for this width and text
    if (!same_width) {
        const bool same_text = !edit_lines_.empty() && edit_text_ == text;
        if (same_text && other_width_ == content_width &&
            other_heights_.size() == edit_lines_.size()) {
            known = std::move(other_heights_);
        }
        other_width_ = same_text ? edit_width_ : 0.0F;
        block_cache_.clear();  // different width
        other_heights_.clear();
        if (same_text) {
            for (const EditLine& line : edit_lines_) {
                other_heights_.push_back(line.block < 0 ? line.height : -1.0F);
            }
        }
    } else {
        other_width_ = 0.0F;  // the text changed
    }
    edit_width_ = content_width;

    // Reusable work, indexed by the content of the line.
    struct Cached {
        float height = 0.0F;
        Shaped shaped;
        MarkdownState state;
        std::shared_ptr<const InlineSpans> joined;
    };
    std::unordered_map<std::string_view, Cached> previous;
    if (same_width) {
        previous.reserve(edit_lines_.size());
        for (EditLine& line : edit_lines_) {
            if (line.block >= 0) {
                continue;  // its height is that of the drawing, not of the line
            }
            Cached& cached = previous[std::string_view(edit_text_).substr(line.start, line.length)];
            cached.height = line.height;
            cached.state = line.state;
            cached.joined = line.joined;
            if (line.shaped.paragraph) {
                cached.shaped = std::move(line.shaped);
            }
        }
    }

    // With a fixed-width font, a line that fits is one row high: there is no need
    // to lay it out to know it, and in huge documents that is nearly all of them.
    MarkdownState mono;
    mono.fence = '`';  // measure with the code font, also in live view
    const auto advance = [&](char letter) {
        return make_line(theme, std::string(64, letter), mono, false, false)
                   .paragraph->getMaxIntrinsicWidth() /
               64.0F;
    };
    const float cell = advance('M');
    const bool monospace = cell > 0.0F && std::abs(cell - advance('i')) < 0.01F;
    const float row = make_line(theme, "M", mono, false, false).paragraph->getHeight();
    const size_t fitting = monospace && content_width > 2.0F * cell
                               ? static_cast<size_t>(content_width / cell) - 1  // one spare
                               : 0;

    const std::optional<Widths> widths = live_ ? std::optional<Widths>(theme) : std::nullopt;
    const float prose_row =
        live_ ? make_line(theme, "M", {}, false, false).paragraph->getHeight() : row;

    // In live view some lines depend on others: definitions, paragraphs, indented code.
    std::vector<std::string_view> views;
    LinkDefinitions links;
    std::vector<std::shared_ptr<const InlineSpans>> joined;
    std::vector<bool> indented;
    if (live_) {
        for (size_t at = 0;;) {
            const size_t end = std::min(text.find('\n', at), text.size());
            views.push_back(text.substr(at, end - at));
            if (end == text.size()) {
                break;
            }
            at = end + 1;
        }
        links = link_definitions(views);
        joined = paragraph_spans(views, links);
        indented = indented_code_lines(views);
    }
    const bool links_changed = links != links_;
    links_ = std::move(links);

    std::vector<EditLine> lines;
    float top = 0.0F;
    MarkdownState state;
    for (size_t start = 0;;) {
        const size_t end = std::min(text.find('\n', start), text.size());
        const std::string_view content = text.substr(start, end - start);
        EditLine line{.start = start, .length = content.size(), .top = top, .state = state};
        const bool first = lines.empty();
        if (live_) {
            line.joined = joined[lines.size()];
            // Indented code looks like a fenced block that nothing closes.
            if (indented[lines.size()]) {
                line.state.fence = '~';
                line.state.fence_length = std::string_view::npos;
                line.state.language.clear();
                static_cast<void>(quote_prefix(content, 8, line.state.quote));
            }
        }
        // A code or data file looks like one block of its language.
        if (!source_language_.empty()) {
            line.state = MarkdownState{};
            line.state.fence = '~';
            line.state.fence_length = std::string_view::npos;
            line.state.language = source_language_;
        }
        line.after_blank =
            first ||
            text.substr(lines.back().start, lines.back().length).find_first_not_of(" \t") ==
                std::string_view::npos;
        const auto found = previous.find(content);
        const bool same_look =
            found != previous.end() && !links_changed &&
            (found->second.joined && line.joined ? *found->second.joined == *line.joined
                                                 : found->second.joined == line.joined);
        if (same_look) {
            line.height = found->second.height;
            // Same font, other colours: the paragraph is rebuilt when painted.
            if (found->second.state == line.state) {
                line.shaped = std::move(found->second.shaped);
            }
        } else if (lines.size() < known.size() && known[lines.size()] >= 0.0F) {
            line.height = known[lines.size()];
        } else if (const auto columns = fixed_columns(content);
                   (!live_ || is_code(content, line.state)) && columns && *columns <= fitting) {
            line.height = row;
        } else if (live_ && !is_code(content, line.state) && heading_level(content, state) == 0 &&
                   content.find("<img") == std::string_view::npos &&
                   content.find('$') == std::string_view::npos &&
                   content.find("![") == std::string_view::npos &&
                   widths->fits(content, content_width)) {
            line.height = prose_row;
        } else {
            line.height = make_line(theme, content, line.state, first, live_, line.after_blank,
                                    line.joined.get())
                              .paragraph->getHeight();
        }
        state = advance_markdown(content, std::move(state), first);
        top += line.height;
        lines.push_back(std::move(line));
        if (end == text.size()) {
            break;
        }
        start = end + 1;
    }
    previous.clear();  // its keys point into edit_text_
    edit_lines_ = std::move(lines);
    edit_text_ = text;
    blocks_.clear();
    rendered_.clear();
    if (live_) {
        layout_blocks(theme, content_width, edit_text_);
    }
}

// Index of the line that contains byte `pos`.
size_t DocumentRenderer::edit_line_of(size_t pos) const {
    const auto after =
        std::upper_bound(edit_lines_.begin(), edit_lines_.end(), pos,
                         [](size_t value, const EditLine& line) { return value < line.start; });
    return after == edit_lines_.begin() ? 0 : static_cast<size_t>(after - edit_lines_.begin()) - 1;
}

// Index of the line at height `y` (relative to the text).
size_t DocumentRenderer::edit_line_at(float y) const {
    const auto found =
        std::partition_point(edit_lines_.begin(), edit_lines_.end(),
                             [y](const EditLine& line) { return line.top + line.height <= y; });
    return found == edit_lines_.end() ? edit_lines_.size() - 1
                                      : static_cast<size_t>(found - edit_lines_.begin());
}

SkRect DocumentRenderer::edit_caret_rect(const Theme& theme, float content_width,
                                         std::string_view text, size_t pos) {
    layout_edit(theme, content_width, text);
    pos = std::min(pos, text.size());
    // The cursor line shows as written (unless the selection already makes it so).
    if (const size_t index = edit_line_of(pos); hides(index)) {
        activate(theme, text, index, index);
    }
    const EditLine& line = edit_lines_[edit_line_of(pos)];
    const std::string_view content = text.substr(line.start, line.length);
    const size_t offset = std::min(pos - line.start, content.size());
    textlayout::Paragraph& paragraph = line_paragraph(theme, text, edit_line_of(pos));
    const size_t unit = utf8::utf16_length(content.substr(0, offset));

    float x = 0.0F;
    float y = 0.0F;
    if (offset > 0 && offset < content.size()) {
        const size_t width =
            utf8::utf16_length(content.substr(offset, utf8::next(content, offset) - offset));
        const auto rects = line_boxes(line.shaped, unit, unit + width);
        if (!rects.empty()) {
            x = rects.front().left();
            y = rects.front().top();
        }
    } else if (offset > 0) {
        const size_t before = utf8::prev(content, offset);
        const auto rects =
            line_boxes(line.shaped, utf8::utf16_length(content.substr(0, before)), unit);
        if (!rects.empty()) {
            x = rects.back().right();
            y = rects.back().top();
        }
    }
    const float tall =
        live_ && line.length == 0 ? line.height
        : live_ ? std::max(theme.editor_line_height(),
                           paragraph.getHeight() /
                               static_cast<float>(std::max<size_t>(paragraph.lineNumber(), 1)))
                : theme.editor_line_height();
    return SkRect::MakeXYWH(theme.margin_x + x, kMarginTop + line.top + y, 2.0F, tall);
}

size_t DocumentRenderer::edit_position_at(const Theme& theme, float content_width,
                                          std::string_view text, float x, float y) {
    layout_edit(theme, content_width, text);
    const size_t index = edit_line_at(y - kMarginTop);
    const EditLine& line = edit_lines_[index];
    const std::string_view content = text.substr(line.start, line.length);
    if (drawn_as_block(index)) {
        const LineBlock& block = blocks_[static_cast<size_t>(line.block)];
        const EditLine& first = edit_lines_[block.first];
        const EditLine& last = edit_lines_[block.last];
        return y - kMarginTop < first.top + (first.height / 2.0F) ? first.start
                                                                  : last.start + last.length;
    }
    textlayout::Paragraph& paragraph = line_paragraph(theme, text, index);
    const float px = x - theme.margin_x;
    const float py = y - kMarginTop - line.top;
    int unit = 0;
    if (line.shaped.head && px < line.shaped.indent && py < line.shaped.head->getHeight()) {
        unit = line.shaped.head->getGlyphPositionAtCoordinate(px, py).position;
    } else {
        unit = paragraph.getGlyphPositionAtCoordinate(px - line.shaped.indent, py).position +
               static_cast<int>(line.shaped.head_units);
    }
    const std::vector<HiddenMark> gone = hidden_in(index);
    const std::string visible = shown_text(content, gone);
    const size_t shown = std::min(
        utf8::byte_offset(visible, static_cast<size_t>(std::max(unit, 0))), visible.size());
    return line.start + std::min(to_source(shown, gone), content.size());
}

float DocumentRenderer::gutter_width(const Theme& theme, std::string_view text) {
    const auto lines = static_cast<size_t>(std::ranges::count(text, '\n')) + 1;
    const size_t digits = std::max<size_t>(std::to_string(lines).size(), 3);
    return std::ceil((static_cast<float>(digits) * theme.editor_font_size() * 0.62F) + 36.0F);
}

float DocumentRenderer::edit_content_height(const Theme& theme, float content_width,
                                            std::string_view text) {
    layout_edit(theme, content_width, text);
    return edit_lines_.back().top + edit_lines_.back().height + (2.0F * kMarginTop);
}

std::vector<vellum::editor::Range> DocumentRenderer::marks(std::string_view text,
                                                           size_t index) const {
    if (!speller_ || index >= edit_lines_.size()) {
        return {};
    }
    const EditLine& line = edit_lines_[index];
    const std::string_view content = text.substr(line.start, line.length);
    const size_t first = content.find_first_not_of(" \t>");
    const bool fence =
        first != std::string_view::npos &&
        (content.substr(first).starts_with("```") || content.substr(first).starts_with("~~~"));
    if (fence || line.state.fence != '\0' || line.state.comment || line.state.front_matter) {
        return {};
    }
    return speller_(content);
}

std::optional<vellum::editor::Range> DocumentRenderer::marked_at(std::string_view text,
                                                                 size_t pos) const {
    for (size_t i = 0; i < edit_lines_.size(); ++i) {
        const EditLine& line = edit_lines_[i];
        if (pos < line.start || pos > line.start + line.length ||
            line.start + line.length > text.size()) {
            continue;
        }
        for (const vellum::editor::Range& word : marks(text, i)) {
            if (pos >= line.start + word.start && pos <= line.start + word.end) {
                return vellum::editor::Range{line.start + word.start, line.start + word.end};
            }
        }
    }
    return std::nullopt;
}

void DocumentRenderer::draw_edit(SkCanvas* canvas, const Theme& theme, float content_width,
                                 float viewport_height, std::string_view text, size_t cursor_pos,
                                 size_t selection_anchor, bool cursor_visible, float scroll_offset,
                                 const std::vector<vellum::editor::Range>* matches,
                                 size_t current) {
    layout_edit(theme, content_width, text);
    if (live_) {
        size_t a = edit_line_of(std::min(cursor_pos, text.size()));
        size_t b = edit_line_of(std::min(selection_anchor, text.size()));
        // While searching, the line of the current match is opened.
        if (matches != nullptr && current < matches->size()) {
            a = b = edit_line_of(std::min((*matches)[current].start, text.size()));
        }
        // With a huge selection only the cursor line is opened.
        const bool small = std::max(a, b) - std::min(a, b) < 200;
        activate(theme, text, small ? std::min(a, b) : a, small ? std::max(a, b) : a);
    }
    canvas->save();
    canvas->clipRect(SkRect::MakeWH(content_width + (2.0F * theme.margin_x), viewport_height));
    canvas->translate(0.0F, -scroll_offset);

    const size_t from = std::min({cursor_pos, selection_anchor, text.size()});
    const size_t to = std::min(std::max(cursor_pos, selection_anchor), text.size());
    const size_t first = edit_line_at(scroll_offset - kMarginTop);
    size_t last = first;
    const size_t current_line = edit_line_of(std::min(cursor_pos, text.size()));
    const SkFont numbers =
        family_font(theme.monospace_font_family, theme.editor_font_size() * 0.92F);
    // Consecutive lines without gaps around the cursor.
    size_t focus_first = current_line;
    size_t focus_last = current_line;
    if (focus_) {
        const auto blank = [&](size_t i) {
            return text.substr(edit_lines_[i].start, edit_lines_[i].length)
                       .find_first_not_of(" \t") == std::string_view::npos;
        };
        while (focus_first > 0 && !blank(focus_first) && !blank(focus_first - 1)) {
            --focus_first;
        }
        while (focus_last + 1 < edit_lines_.size() && !blank(focus_last) &&
               !blank(focus_last + 1)) {
            ++focus_last;
        }
    }
    for (size_t i = first; i < edit_lines_.size(); ++i) {
        const EditLine& line = edit_lines_[i];
        const float y = kMarginTop + line.top;
        if (y > scroll_offset + viewport_height) {
            break;
        }
        last = i;
        if (drawn_as_block(i)) {
            const auto at = static_cast<size_t>(line.block);
            if (i == blocks_[at].first) {
                const std::string number = std::to_string(i + 1);
                const float wide =
                    numbers.measureText(number.data(), number.size(), SkTextEncoding::kUTF8);
                canvas->drawSimpleText(number.data(), number.size(), SkTextEncoding::kUTF8,
                                       theme.margin_x - 18.0F - wide,
                                       y + theme.editor_line_height() * 0.75F, numbers,
                                       fill(theme.gutter_text_color));
                canvas->save();
                canvas->translate(block_indent(theme, blocks_[at]), y + 8.0F - rendered_[at]->top);
                draw_preview(canvas, rendered_[at]->layout, theme, 0.0F, 1.0e9F);
                canvas->restore();
            }
            continue;
        }
        textlayout::Paragraph& paragraph = line_paragraph(theme, text, i);
        const bool here_line = i == current_line;
        LiveLine formatted;
        if (live_) {
            formatted = live_line(text.substr(line.start, line.length), line.state, i == 0,
                                  line.after_blank);
        }
        if (formatted.code) {
            const float inset = 4.0F * static_cast<float>(formatted.quote) + 8.0F;
            canvas->drawRect(SkRect::MakeXYWH(theme.margin_x - 8.0F + inset - 8.0F, y,
                                              content_width + 16.0F - (inset - 8.0F), line.height),
                             fill(theme.code_block_color));
        }
        if (here_line && from == to) {
            canvas->drawRect(
                SkRect::MakeXYWH(0.0F, y, content_width + (2.0F * theme.margin_x), line.height),
                fill(theme.editor_line_color));
        }
        // The number goes with the first row, even if the line wraps.
        const std::string number = std::to_string(i + 1);
        const float wide = numbers.measureText(number.data(), number.size(), SkTextEncoding::kUTF8);
        canvas->drawSimpleText(number.data(), number.size(), SkTextEncoding::kUTF8,
                               theme.margin_x - 18.0F - wide, y + paragraph.getAlphabeticBaseline(),
                               numbers,
                               fill(here_line ? theme.text_color : theme.gutter_text_color));
        const size_t begin = std::max(from, line.start);
        const size_t end = std::min(to, line.start + line.length);
        if (begin < end) {
            for (const SkRect& box : line_boxes(line.shaped, unit_at(text, i, begin - line.start),
                                                unit_at(text, i, end - line.start))) {
                canvas->drawRect(box.makeOffset(theme.margin_x, y), fill(theme.selection_color));
            }
        }
        if (matches != nullptr) {
            const size_t line_to = line.start + line.length;
            auto it = std::lower_bound(
                matches->begin(), matches->end(), line.start,
                [](const vellum::editor::Range& r, size_t at) { return r.end <= at; });
            for (; it != matches->end() && it->start < line_to; ++it) {
                const size_t a = std::max(it->start, line.start) - line.start;
                const size_t b = std::min(it->end, line_to) - line.start;
                const bool here = static_cast<size_t>(it - matches->begin()) == current;
                for (const SkRect& box :
                     line_boxes(line.shaped, unit_at(text, i, a), unit_at(text, i, b))) {
                    canvas->drawRect(box.makeOffset(theme.margin_x, y),
                                     fill(here ? theme.find_current_color : theme.find_color));
                }
            }
        }
        if (line.shaped.head) {
            line.shaped.head->paint(canvas, theme.margin_x, y);
        }
        paint_rich(canvas, paragraph, line.shaped.images, theme.margin_x + line.shaped.indent, y);
        if (live_ && hides(i)) {
            if (!formatted.language.empty()) {
                const std::string_view label = formatted.language;
                const float label_width =
                    numbers.measureText(label.data(), label.size(), SkTextEncoding::kUTF8);
                canvas->drawSimpleText(label.data(), label.size(), SkTextEncoding::kUTF8,
                                       theme.margin_x + content_width - label_width,
                                       y + paragraph.getAlphabeticBaseline(), numbers,
                                       fill(theme.muted_text_color));
            }
            for (int depth = 0; depth < formatted.quote; ++depth) {
                canvas->drawRect(
                    SkRect::MakeXYWH(theme.margin_x - 12.0F + static_cast<float>(depth) * 4.0F, y,
                                     2.5F, line.height),
                    fill(theme.chrome_accent_color));
            }
            if (formatted.box != std::string_view::npos) {
                const size_t unit = unit_at(text, i, formatted.box - 3);
                for (const SkRect& glyph : line_boxes(line.shaped, unit, unit + 1)) {
                    const float side = std::round(theme.editor_font_size() * 0.95F);
                    const float cx = theme.margin_x + glyph.centerX();
                    const float cy = y + glyph.centerY();
                    const SkRect square =
                        SkRect::MakeXYWH(cx - (side / 2.0F), cy - (side / 2.0F), side, side);
                    if (formatted.done) {
                        canvas->drawRoundRect(square, 3.0F, 3.0F, fill(theme.list_marker_color));
                        const SkPaint tick = stroke(theme.background_color, 2.0F);
                        canvas->drawLine(square.left() + (side * 0.22F), cy,
                                         square.left() + (side * 0.42F), cy + (side * 0.2F), tick);
                        canvas->drawLine(square.left() + (side * 0.42F), cy + (side * 0.2F),
                                         square.left() + (side * 0.78F), cy - (side * 0.2F), tick);
                    } else {
                        canvas->drawRoundRect(square, 3.0F, 3.0F,
                                              stroke(theme.list_marker_color, 1.5F));
                    }
                }
            }
            if (formatted.rule) {
                canvas->drawRect(
                    SkRect::MakeXYWH(theme.margin_x, y + (line.height / 2.0F), content_width, 1.5F),
                    fill(theme.gutter_text_color));
            }
        }
        for (const vellum::editor::Range& word : marks(text, i)) {
            // The word being typed is not underlined.
            if (from == to && cursor_pos == line.start + word.end) {
                continue;
            }
            for (const SkRect& box : line_boxes(line.shaped, unit_at(text, i, word.start),
                                                unit_at(text, i, word.end))) {
                wavy_line(canvas, box.makeOffset(theme.margin_x, y));
            }
        }
        if (focus_ && (i < focus_first || i > focus_last)) {
            canvas->drawRect(
                SkRect::MakeXYWH(0.0F, y, content_width + (2.0F * theme.margin_x), line.height),
                fill(SkColorSetA(theme.background_color, 0xB0)));
        }
    }
    // Only the paragraphs near the visible area are kept.
    constexpr size_t kKeep = 100;
    for (size_t i = 0; i < edit_lines_.size(); ++i) {
        if (i + kKeep < first || i > last + kKeep) {
            edit_lines_[i].shaped.paragraph.reset();
        }
    }

    // Asking for the cursor position opens its line: not done if it is in a drawn
    // block (while searching, what is open is the match).
    drawn_caret_.reset();
    if (!drawn_as_block(edit_line_of(std::min(cursor_pos, text.size())))) {
        const SkRect caret = edit_caret_rect(theme, content_width, text, cursor_pos);
        drawn_caret_ = caret.makeOffset(0.0F, -scroll_offset);
        if (cursor_visible) {
            canvas->drawRect(caret, fill(theme.chrome_accent_color));
        }
    }
    canvas->restore();
}

}  // namespace vellum::render
