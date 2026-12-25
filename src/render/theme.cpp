// SPDX-License-Identifier: MIT
#include "render/theme.h"

#include "render/fonts.h"

namespace vellum::render {

Theme light_theme() {
    Theme theme;
    const auto rgb = [](unsigned value) { return static_cast<SkColor>(0xFF000000U | value); };
    theme.background_color = rgb(0xFFFFFF);
    theme.text_color = rgb(0x24292F);
    theme.heading_color = rgb(0x111418);
    theme.code_background_color = rgb(0xEDF0F3);
    theme.inline_code_border_color = SkColorSetARGB(30, 0, 0, 0);
    theme.code_text_color = rgb(0xA0401A);
    theme.link_color = rgb(0x0A63C9);
    theme.quote_color = rgb(0x57606A);
    theme.rule_color = rgb(0xD8DEE4);
    theme.list_marker_color = rgb(0x3B6FD4);
    theme.selection_color = SkColorSetARGB(0x45, 0x3B, 0x6F, 0xD4);

    theme.syntax_keyword_color = rgb(0x8250DF);
    theme.syntax_string_color = rgb(0x1A6E31);
    theme.syntax_comment_color = rgb(0x737C86);
    theme.syntax_number_color = rgb(0xB35900);
    theme.syntax_function_color = rgb(0x0A55B5);
    theme.syntax_type_color = rgb(0x8A5A00);
    theme.syntax_operator_color = rgb(0x00707F);
    theme.syntax_punctuation_color = rgb(0x57606A);

    theme.find_color = SkColorSetARGB(0x60, 0xFF, 0xD3, 0x3D);
    theme.find_current_color = SkColorSetARGB(0x90, 0xFF, 0x8C, 0x1A);

    theme.code_block_color = rgb(0xF6F8FA);
    theme.table_header_color = rgb(0xEFF2F5);
    theme.table_stripe_color = SkColorSetARGB(8, 0, 0, 0);
    theme.diff_added_color = rgb(0x1A7F37);
    theme.diff_removed_color = rgb(0xC93C50);
    theme.alert_colors = {rgb(0x0A63C9), rgb(0x0F7B6C), rgb(0x8250DF), rgb(0x9A6700),
                          rgb(0xC93C50)};

    theme.diagram_node_color = rgb(0xEEF2FB);
    theme.diagram_border_color = rgb(0x8A9CC9);
    theme.diagram_line_color = rgb(0x57668A);
    theme.diagram_note_color = rgb(0xFFF5D1);
    theme.chart_colors = {rgb(0x3B6FD4), rgb(0x4C9A2A), rgb(0xC08A1E), rgb(0xD1495B),
                          rgb(0x8250DF), rgb(0x1587B8), rgb(0xD9691E), rgb(0x0F8F7F)};

    theme.tab_bar_color = rgb(0xE3E7EC);
    theme.menubar_bg_color = rgb(0xF2F4F7);
    theme.sidebar_bg_color = rgb(0xF2F4F7);
    theme.statusbar_bg_color = rgb(0xF2F4F7);
    theme.chrome_text_color = rgb(0x4A525C);
    theme.chrome_accent_color = rgb(0x3B6FD4);
    theme.chrome_border_color = rgb(0xD0D7DE);
    theme.chrome_button_active_bg = rgb(0xDCE2EA);
    theme.proportional_font_family = preferred_sans();
    theme.monospace_font_family = preferred_mono();
    theme.md_heading_color = rgb(0x0451A5);
    theme.md_marker_color = rgb(0x2D5FC4);
    theme.md_bold_color = rgb(0x000080);
    theme.md_italic_color = rgb(0x8250DF);
    theme.md_code_color = rgb(0xA31515);
    theme.md_link_color = rgb(0x0A63C9);
    theme.md_url_color = rgb(0x0F7B6C);
    theme.md_quote_color = rgb(0x3F7A2E);
    theme.editor_line_color = SkColorSetARGB(0x0A, 0x1F, 0x29, 0x37);
    theme.gutter_text_color = rgb(0x9AA4B2);
    theme.popup_color = rgb(0xFFFFFF);
    theme.popup_border_color = SkColorSetARGB(0x24, 0x1F, 0x29, 0x37);
    theme.hover_color = SkColorSetARGB(0x10, 0x1F, 0x29, 0x37);
    theme.shadow_color = SkColorSetARGB(0x2E, 0x1F, 0x29, 0x37);
    theme.muted_text_color = rgb(0x6A737F);
    theme.mark_background_color = rgb(0xFFF0A3);
    theme.mark_text_color = rgb(0x24292F);
    return theme;
}

Theme default_theme() {
    Theme theme;
    theme.proportional_font_family = preferred_sans();
    theme.monospace_font_family = preferred_mono();
    return theme;
}

}  // namespace vellum::render
