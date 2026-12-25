// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Colours and typography. */

#include <array>
#include <string>

#include "include/core/SkColor.h"

namespace vellum::render {

/// @brief Visual parameters to render a document: base typography and colour
/// palette (dark bluish scheme).
///
/// The family names ("sans-serif"/"monospace") are generic aliases: on Linux
/// fontconfig resolves them against system fonts; on Windows
/// SkFontMgr_New_Custom_Directory resolves them against the fonts in
/// assets/fonts/ (see cmake/Fonts.cmake and assets/fonts/README.md), so families
/// with those names (or equivalent aliases) must exist there for the Windows
/// build to show text.
struct Theme {
    float base_font_size = 16.0F;          ///< Font size of body text.
    float line_height_multiplier = 1.55F;  ///< Line height factor.

    SkColor background_color = SkColorSetRGB(0x16, 0x18, 0x1D);       ///< Page background.
    SkColor text_color = SkColorSetRGB(0xD3, 0xD8, 0xE3);             ///< Body text.
    SkColor heading_color = SkColorSetRGB(0xF2, 0xF5, 0xFA);          ///< Headings.
    SkColor code_background_color = SkColorSetRGB(0x2A, 0x2F, 0x3A);  ///< Inline code background.
    /// @brief Inline code border.
    SkColor inline_code_border_color = SkColorSetARGB(40, 0xFF, 0xFF, 0xFF);
    SkColor code_text_color = SkColorSetRGB(0xF0, 0xA9, 0x8A);    ///< Inline code text.
    SkColor link_color = SkColorSetRGB(0x6C, 0xB6, 0xFF);         ///< Links.
    SkColor quote_color = SkColorSetRGB(0x98, 0xA1, 0xB3);        ///< Quoted text.
    SkColor rule_color = SkColorSetRGB(0x2E, 0x33, 0x3D);         ///< Horizontal rules.
    SkColor list_marker_color = SkColorSetRGB(0x7A, 0xA2, 0xF7);  ///< List bullets and numbers.

    // Text selection colour in the preview (translucent blue).
    SkColor selection_color = SkColorSetARGB(0x55, 0x7A, 0xA2, 0xF7);  ///< Selection.

    // Syntax highlighting colours for code blocks.
    SkColor syntax_keyword_color = SkColorSetRGB(0xC7, 0x92, 0xEA);      ///< Code keywords.
    SkColor syntax_string_color = SkColorSetRGB(0xA5, 0xD6, 0xA7);       ///< Code strings.
    SkColor syntax_comment_color = SkColorSetRGB(0x6B, 0x75, 0x89);      ///< Code comments.
    SkColor syntax_number_color = SkColorSetRGB(0xF7, 0xA0, 0x72);       ///< Code numbers.
    SkColor syntax_function_color = SkColorSetRGB(0x82, 0xAA, 0xFF);     ///< Function names.
    SkColor syntax_type_color = SkColorSetRGB(0xFF, 0xCB, 0x6B);         ///< Type names.
    SkColor syntax_operator_color = SkColorSetRGB(0x89, 0xDD, 0xFF);     ///< Operators.
    SkColor syntax_punctuation_color = SkColorSetRGB(0x9A, 0xA5, 0xBD);  ///< Punctuation.

    // Search matches (the current one stronger).
    SkColor find_color = SkColorSetARGB(0x4A, 0xE0, 0xAF, 0x68);          ///< Search matches.
    SkColor find_current_color = SkColorSetARGB(0x80, 0xFF, 0x9E, 0x64);  ///< Current search match.

    // Code blocks and tables.
    SkColor code_block_color = SkColorSetRGB(0x1E, 0x21, 0x28);    ///< Code block background.
    SkColor table_header_color = SkColorSetRGB(0x26, 0x2B, 0x36);  ///< Table header background.
    SkColor table_stripe_color = SkColorSetARGB(12, 0xFF, 0xFF, 0xFF);  ///< Alternate table rows.
    SkColor diff_added_color = SkColorSetRGB(0x9E, 0xCE, 0x6A);         ///< Added diff lines.
    SkColor diff_removed_color = SkColorSetRGB(0xF7, 0x76, 0x8E);       ///< Removed diff lines.

    // "> [!NOTE]" alerts: note, tip, important, warning, caution.
    /// @brief One colour per alert kind.
    std::array<SkColor, 5> alert_colors = {
        SkColorSetRGB(0x6C, 0xB6, 0xFF), SkColorSetRGB(0x73, 0xDA, 0xCA),
        SkColorSetRGB(0xBB, 0x9A, 0xF7), SkColorSetRGB(0xE0, 0xAF, 0x68),
        SkColorSetRGB(0xF7, 0x76, 0x8E)};

    // Diagrams.
    SkColor diagram_node_color = SkColorSetRGB(0x26, 0x2C, 0x3A);    ///< Diagram node fill.
    SkColor diagram_border_color = SkColorSetRGB(0x5A, 0x6B, 0x94);  ///< Diagram node border.
    SkColor diagram_line_color = SkColorSetRGB(0x8E, 0x9B, 0xBD);    ///< Diagram lines.
    SkColor diagram_note_color = SkColorSetRGB(0x3A, 0x34, 0x24);    ///< Diagram notes.
    /// @brief Chart series.
    std::array<SkColor, 8> chart_colors = {
        SkColorSetRGB(0x7A, 0xA2, 0xF7), SkColorSetRGB(0x9E, 0xCE, 0x6A),
        SkColorSetRGB(0xE0, 0xAF, 0x68), SkColorSetRGB(0xF7, 0x76, 0x8E),
        SkColorSetRGB(0xBB, 0x9A, 0xF7), SkColorSetRGB(0x7D, 0xCF, 0xFF),
        SkColorSetRGB(0xFF, 0x9E, 0x64), SkColorSetRGB(0x73, 0xDA, 0xCA)};

    SkColor tab_bar_color = SkColorSetRGB(0x0F, 0x11, 0x15);  ///< Tab bar background.

    // Interface colours (chrome: menu bar, side bar, status bar).
    SkColor menubar_bg_color = SkColorSetRGB(0x1D, 0x20, 0x27);     ///< Menu bar background.
    SkColor sidebar_bg_color = SkColorSetRGB(0x1A, 0x1D, 0x23);     ///< Side panel background.
    SkColor statusbar_bg_color = SkColorSetRGB(0x1D, 0x20, 0x27);   ///< Status bar background.
    SkColor chrome_text_color = SkColorSetRGB(0xAE, 0xB6, 0xC6);    ///< Interface text.
    SkColor chrome_accent_color = SkColorSetRGB(0x7A, 0xA2, 0xF7);  ///< Interface accent.
    SkColor chrome_border_color = SkColorSetRGB(0x2E, 0x33, 0x3D);  ///< Interface borders.
    /// @brief Active button background.
    SkColor chrome_button_active_bg = SkColorSetRGB(0x2E, 0x33, 0x3D);

    // Menus and floating panels.
    SkColor popup_color = SkColorSetRGB(0x21, 0x24, 0x2D);  ///< Menu and panel background.
    /// @brief Menu and panel border.
    SkColor popup_border_color = SkColorSetARGB(0x1F, 0xFF, 0xFF, 0xFF);
    SkColor hover_color = SkColorSetARGB(0x16, 0xFF, 0xFF, 0xFF);   ///< Item under the pointer.
    SkColor shadow_color = SkColorSetARGB(0x66, 0x00, 0x00, 0x00);  ///< Shadows.
    SkColor muted_text_color = SkColorSetRGB(0x7F, 0x88, 0x9B);     ///< Secondary text.

    // Editor: Markdown coloured while typing, current line and numbers.
    SkColor md_heading_color = SkColorSetRGB(0x56, 0x9C, 0xD6);          ///< Editor headings.
    SkColor md_marker_color = SkColorSetRGB(0x67, 0x96, 0xE6);           ///< Editor markers.
    SkColor md_bold_color = SkColorSetRGB(0x6F, 0xB3, 0xE8);             ///< Editor bold text.
    SkColor md_italic_color = SkColorSetRGB(0xC5, 0x86, 0xC0);           ///< Editor italic text.
    SkColor md_code_color = SkColorSetRGB(0xCE, 0x91, 0x78);             ///< Editor code.
    SkColor md_link_color = SkColorSetRGB(0x9C, 0xDC, 0xFE);             ///< Editor link text.
    SkColor md_url_color = SkColorSetRGB(0x4E, 0xC9, 0xB0);              ///< Editor URLs.
    SkColor md_quote_color = SkColorSetRGB(0x6A, 0x99, 0x55);            ///< Editor quotes.
    SkColor editor_line_color = SkColorSetARGB(0x0C, 0xFF, 0xFF, 0xFF);  ///< Current line.
    SkColor gutter_text_color = SkColorSetRGB(0x56, 0x5E, 0x70);         ///< Line numbers.

    // <mark> highlight.
    SkColor mark_background_color = SkColorSetRGB(0x6B, 0x5B, 0x12);  ///< Highlighter background.
    SkColor mark_text_color = SkColorSetRGB(0xFF, 0xFF, 0xFF);        ///< Highlighted text.

    std::string proportional_font_family = "sans-serif";  ///< Document font family.
    std::string monospace_font_family = "monospace";      ///< Code font family.

    // Fixed horizontal margin on each side of the content. Shared by
    // ParagraphBuilder (to know at what width to lay the text out) and
    // DocumentRenderer (to know where to draw it): they must match, so it lives in
    // one place.
    float margin_x = 24.0F;  ///< Side margin of the content.

    /// @brief The editor uses a slightly smaller font and more air than the preview.
    [[nodiscard]] float editor_font_size() const { return base_font_size * 0.9F; }
    /// @brief Height of an editor line.
    [[nodiscard]] float editor_line_height() const {
        return editor_font_size() * editor_line_factor();
    }
    /// @brief Line height factor of the editor.
    [[nodiscard]] float editor_line_factor() const {
        return line_height_multiplier > 1.55F ? line_height_multiplier : 1.55F;
    }

    /// @brief Factor applied to base_font_size per heading level (index 0 is H1,
    /// index 5 is H6).
    [[nodiscard]] float heading_scale(unsigned level) const {
        static constexpr float kScales[] = {2.0F, 1.5F, 1.25F, 1.1F, 1.0F, 0.9F};
        const unsigned index = (level >= 1 && level <= 6) ? (level - 1) : 5;
        return kScales[index];
    }

    bool operator==(const Theme&) const = default;  ///< Field by field equality.
};

Theme default_theme();  ///< dark
Theme light_theme();    ///< The light colour scheme.

}  // namespace vellum::render
