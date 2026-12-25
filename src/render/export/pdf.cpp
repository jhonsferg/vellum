// SPDX-License-Identifier: MIT
#include "render/export/pdf.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "include/core/SkAnnotation.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkData.h"
#include "include/core/SkStream.h"
#include "include/docs/SkPDFDocument.h"
#include "include/docs/SkPDFJpegHelpers.h"
#include "render/document_renderer.h"
#include "render/image_store.h"
#include "render/paragraph_builder.h"
#include "render/theme.h"

namespace vellum::render {

namespace {

namespace textlayout = skia::textlayout;

constexpr float kPageWidth = 595.0F;  // A4 in points
constexpr float kPageHeight = 842.0F;
constexpr float kMargin = 48.0F;
constexpr float kScale = 0.75F;  // one CSS pixel in points
constexpr float kWidth = (kPageWidth - (2.0F * kMargin)) / kScale;
constexpr float kHeight = (kPageHeight - (2.0F * kMargin)) / kScale;

// Vertical stretch that must not be cut.
struct Span {
    float top;
    float bottom;
};

// Origin of the text of a block (code has padding on top).
float text_top(const ParagraphBlock& block) {
    return block.type == VMD_NODE_CODE_BLOCK && block.paragraph
               ? block.top + std::max(0.0F, (block.height - block.paragraph->getHeight()) * 0.5F)
               : block.top;
}

std::vector<Span> unbreakable(const std::vector<ParagraphBlock>& blocks) {
    std::vector<Span> spans;
    for (size_t i = 0; i < blocks.size(); ++i) {
        const ParagraphBlock& block = blocks[i];
        const size_t first = spans.size();
        if (block.type == VMD_NODE_TABLE) {
            float y = block.top;
            for (const auto& row : block.table_rows) {
                spans.push_back({y, y + row.height});
                y += row.height;
            }
        } else if (block.paragraph && !block.diagram) {
            std::vector<textlayout::LineMetrics> lines;
            block.paragraph->getLineMetrics(lines);
            const float top = text_top(block);
            for (const auto& line : lines) {
                const auto baseline = static_cast<float>(line.fBaseline);
                spans.push_back({top + baseline - static_cast<float>(line.fAscent),
                                 top + baseline + static_cast<float>(line.fDescent)});
            }
        } else {
            spans.push_back({block.top, block.top + block.height});
        }
        // A heading is not left alone at the foot of the previous page.
        if (i > 0 && blocks[i - 1].heading_level > 0 && spans.size() > first) {
            spans[first].top = blocks[i - 1].top;
        }
    }
    return spans;
}

struct Page {
    float top;
    float bottom;
};

std::vector<Page> paginate(const std::vector<ParagraphBlock>& blocks, float total) {
    const std::vector<Span> spans = unbreakable(blocks);
    // After the last thing there is nothing: the final margin deserves no page.
    float end = 0.0F;
    for (const Span& span : spans) {
        end = std::max(end, span.bottom);
    }
    total = std::min(total, end + 12.0F);
    std::vector<Page> pages;
    // Neither does the top margin: it would give a blank first page.
    float top = blocks.empty() ? 0.0F : blocks.front().top;
    while (top < end - 0.5F && pages.size() < 2000) {
        float bottom = top + kHeight;
        if (bottom >= end) {
            pages.push_back({top, total});
            break;
        }
        // What crosses the end moves whole to the next page.
        for (bool moved = true; moved;) {
            moved = false;
            for (const Span& span : spans) {
                if (span.top < bottom - 0.5F && span.bottom > bottom + 0.5F &&
                    span.top > top + 1.0F) {
                    bottom = span.top;
                    moved = true;
                }
            }
        }
        // Something taller than a page that starts here: it gets its own, scaled down.
        for (const Span& span : spans) {
            if (span.top >= top - 0.5F && span.top <= top + 40.0F && span.bottom - top > kHeight) {
                const ParagraphBlock* whole = nullptr;
                for (const ParagraphBlock& block : blocks) {
                    if (block.diagram && std::abs(block.top - span.top) < 0.5F) {
                        whole = &block;
                    }
                }
                if (whole != nullptr) {
                    bottom = span.bottom;
                }
                break;
            }
        }
        pages.push_back({top, bottom});
        top = bottom;
    }
    if (pages.empty()) {
        pages.push_back({0.0F, total});
    }
    return pages;
}

void annotate_links(SkCanvas* canvas, const ParagraphBuilder& builder, textlayout::Paragraph& text,
                    const std::vector<ParagraphBlock::LinkRange>& links, float x, float y) {
    for (const auto& link : links) {
        const auto boxes = text.getRectsForRange(
            static_cast<unsigned>(link.glyph_start), static_cast<unsigned>(link.glyph_end),
            textlayout::RectHeightStyle::kMax, textlayout::RectWidthStyle::kTight);
        const bool anchor = link.url.starts_with('#');
        const std::string target = anchor ? link.url.substr(1) : link.url;
        // An anchor without a heading would leave a broken destination.
        if (anchor && builder.find_heading(target) < 0) {
            continue;
        }
        const sk_sp<SkData> data = SkData::MakeWithCString(target.c_str());
        for (const auto& box : boxes) {
            if (anchor) {
                SkAnnotateLinkToDestination(canvas, box.rect.makeOffset(x, y), data.get());
            } else if (link.url.find("://") != std::string::npos ||
                       link.url.starts_with("mailto:")) {
                SkAnnotateRectWithURL(canvas, box.rect.makeOffset(x, y), data.get());
            }
        }
    }
}

void annotate(SkCanvas* canvas, const ParagraphBuilder& builder, const Theme& theme,
              const Page& page) {
    for (const ParagraphBlock& block : builder.blocks()) {
        if (block.top + block.height < page.top || block.top >= page.bottom) {
            continue;
        }
        const float left = theme.margin_x + block.indent_x;
        if (block.type == VMD_NODE_TABLE) {
            float y = block.top;
            for (const auto& row : block.table_rows) {
                float x = left;
                for (size_t c = 0; c < row.cells.size(); ++c) {
                    annotate_links(canvas, builder, *row.cells[c].paragraph, row.cells[c].links,
                                   x + 12.0F, y + 6.0F);
                    x += block.column_widths[c];
                }
                y += row.height;
            }
        } else if (block.paragraph) {
            annotate_links(canvas, builder, *block.paragraph, block.links, left, text_top(block));
        }
        if (block.heading_level > 0 && block.top >= page.top) {
            const std::string name = heading_slug(block.text);
            SkAnnotateNamedDestination(canvas, {left, block.top},
                                       SkData::MakeWithCString(name.c_str()).get());
        }
    }
}

}  // namespace

std::optional<std::string> export_pdf(const vellum::mdcore::Document& document,
                                      const std::string& base_dir, const std::string& title) {
    Theme theme = light_theme();
    theme.margin_x = 0.0F;

    ParagraphBuilder builder;
    builder.build(document, theme, kWidth, base_dir);
    // Remote images are waited for: on paper they cannot arrive later.
    ImageStore& images = ImageStore::instance();
    if (images.busy()) {
        images.wait_idle();
        builder.build(document, theme, kWidth, base_dir);
    }

    SkDynamicMemoryWStream stream;
    SkPDF::Metadata metadata = SkPDF::JPEG::MetadataWithCallbacks();
    metadata.fTitle = SkString(title.c_str());
    metadata.fCreator = SkString("vellum");
    const sk_sp<SkDocument> pdf = SkPDF::MakeDocument(&stream, metadata);
    if (!pdf) {
        return std::nullopt;
    }

    DocumentRenderer renderer;
    for (const Page& page : paginate(builder.blocks(), builder.content_height())) {
        SkCanvas* canvas = pdf->beginPage(kPageWidth, kPageHeight);
        canvas->translate(kMargin, kMargin);
        canvas->scale(kScale, kScale);
        const float height = page.bottom - page.top;
        if (height > kHeight + 0.5F) {
            canvas->scale(kHeight / height, kHeight / height);
        }
        // Without the last pixel: the edge of the block starting below would show.
        canvas->clipRect(SkRect::MakeLTRB(-24.0F, 0.0F, kWidth + 4.0F, height - 1.0F));
        renderer.draw_preview(canvas, builder, theme, page.top, height);
        canvas->translate(0.0F, -page.top);
        annotate(canvas, builder, theme, page);
        pdf->endPage();
    }
    pdf->close();

    std::string bytes(stream.bytesWritten(), '\0');
    stream.copyTo(bytes.data());
    return bytes;
}

}  // namespace vellum::render
