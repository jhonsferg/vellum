// SPDX-License-Identifier: MIT
/** @file
 *  @brief Live view: how a line looks without the cursor (markers hidden or
 *  replaced, and its format), how positions translate between written and shown
 *  text, and which groups of lines are drawn as one block. */
#pragma once

#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "render/markdown_highlighter.h"

namespace vellum::render {

/// @brief A marker that is not shown.
struct HiddenMark {
    size_t start = 0;                                    ///< byte in the line
    size_t length = 0;                                   ///< Length in bytes.
    bool opening = false;                                ///< goes before its content
    std::string_view instead{};                          ///< what is shown instead (bullet, box)
    bool operator==(const HiddenMark&) const = default;  ///< Field by field equality.
};

/// @brief Format bits of a span in the live view.
enum LiveFlag : unsigned {
    kLiveBold = 1U,
    kLiveItalic = 2U,
    kLiveStrike = 4U,
    kLiveCode = 8U,
    kLiveLink = 16U,
    kLiveMarker = 32U,
    kLiveQuote = 64U,
    kLiveHeading = 128U,
    kLiveBox = 256U,  // room for a task box
};

/// @brief A formatted span of a line.
struct LiveStyle {
    size_t offset = 0;                                  ///< byte in the written line
    size_t length = 0;                                  ///< Length in bytes.
    unsigned flags = 0;                                 ///< LiveFlag bits.
    bool operator==(const LiveStyle&) const = default;  ///< Field by field equality.
};

/// @brief What stands for an image or a formula in the shown text (U+FFFC).
inline constexpr std::string_view kLiveObjectMark = "\xEF\xBF\xBC";

/// @brief An image or a formula between the text of a line.
struct LiveObject {
    size_t offset = 0;     ///< byte in the written line
    size_t length = 0;     ///< Length of the whole construct, in bytes.
    std::string text;      ///< Image source, or formula without its dollars.
    std::string alt;       ///< Alternative text of an image.
    bool formula = false;  ///< Formula instead of image.
    bool display = false;  ///< Written with "$$".
    float width = 0.0F;    ///< Width asked for by <img>, or 0.
    float height = 0.0F;   ///< Height asked for by <img>, or 0.
    bool operator==(const LiveObject&) const = default;  ///< Field by field equality.
};

/// @brief The "[label]: address" lines of a document, by normalised label.
using LinkDefinitions = std::map<std::string, std::string, std::less<>>;

/// @brief Format of a line that depends on the other lines of its paragraph.
struct InlineSpans {
    std::vector<HiddenMark> marks;                        ///< sorted and non-overlapping
    std::vector<LiveStyle> styles;                        ///< sorted and non-overlapping
    std::vector<LiveObject> objects;                      ///< Images and formulas, in order.
    bool operator==(const InlineSpans&) const = default;  ///< Field by field equality.
};

/// @brief What a line needs to know about the rest of the document.
struct LineContext {
    const LinkDefinitions* links = nullptr;  ///< For links and images by reference.
    const InlineSpans* joined = nullptr;     ///< Replaces what the line alone would say.
};

/// @brief How one line looks without the cursor.
struct LiveLine {
    std::vector<HiddenMark> marks;    ///< sorted and non-overlapping
    std::vector<LiveStyle> styles;    ///< sorted and non-overlapping
    int heading = 0;                  ///< 1 to 6
    int quote = 0;                    ///< quote depth
    bool rule = false;                ///< horizontal rule
    size_t box = std::string::npos;   ///< byte of the task mark, inside [ ]
    bool done = false;                ///< Whether the task is ticked.
    bool code = false;                ///< Line of a code block, fences included.
    bool fence = false;               ///< Opening or closing line of a code block.
    std::string_view language{};      ///< Info string of an opening fence.
    std::vector<LiveObject> objects;  ///< Images and formulas, in order.
};

/// @brief Heading level of the line (1 to 6), or 0.
[[nodiscard]] int heading_level(std::string_view line, const MarkdownState& state);

/// @brief How a line shows. `after_blank`: the previous line is empty, so "---"
/// is a rule and not the underline of a heading.
[[nodiscard]] LiveLine live_line(std::string_view line, const MarkdownState& state, bool first_line,
                                 bool after_blank = true, const LineContext& context = {});

/// @brief The link definitions written anywhere in the document.
[[nodiscard]] LinkDefinitions link_definitions(const std::vector<std::string_view>& lines);

/// @brief Reads each paragraph of several lines as a whole, so that emphasis,
/// links and HTML may start on one line and end on another. One entry per line,
/// null where the line can be read alone.
[[nodiscard]] std::vector<std::shared_ptr<const InlineSpans>> paragraph_spans(
    const std::vector<std::string_view>& lines, const LinkDefinitions& links);

/// @brief Which lines belong to a code block written with four spaces.
[[nodiscard]] std::vector<bool> indented_code_lines(const std::vector<std::string_view>& lines);

/// @brief Byte where the text of a list item or quoted line starts, after its
/// quote marks, indentation, bullet or number and task box; 0 if it has none.
[[nodiscard]] size_t hanging_prefix(std::string_view line);

/// @brief The line as it is shown, with the markers removed or replaced.
[[nodiscard]] std::string shown_text(std::string_view line, const std::vector<HiddenMark>& marks);
/// @brief Byte of the written line -> byte of what is shown.
[[nodiscard]] size_t to_shown(size_t offset, const std::vector<HiddenMark>& marks);
/// @brief The reverse. At the edge of a marker it stays inside the content.
[[nodiscard]] size_t to_source(size_t shown, const std::vector<HiddenMark>& marks);

/// @brief Lines [first, last] drawn formatted when the cursor is outside:
/// tables, images, formulas and diagrams.
struct LineBlock {
    size_t first = 0;                                   ///< First line, from 0.
    size_t last = 0;                                    ///< Last line, inclusive.
    size_t indent = 0;                                  ///< Columns of list indentation.
    bool operator==(const LineBlock&) const = default;  ///< Field by field equality.
};
/// @brief The lines of a block without their list indentation, ready to parse.
/// @param source Text of the lines of the block.
/// @param block The block, as returned by find_line_blocks().
[[nodiscard]] std::string block_source(std::string_view source, const LineBlock& block);

/// @brief Groups of lines that are drawn as a block.
[[nodiscard]] std::vector<LineBlock> find_line_blocks(const std::vector<std::string_view>& lines);

}  // namespace vellum::render
