// SPDX-License-Identifier: MIT
#include "render/fonts.h"

#include "include/core/SkString.h"
#include "include/core/SkTypeface.h"
#include "render/bundled_fonts.h"
#ifdef _WIN32
#include "include/ports/SkFontMgr_directory.h"
#else
#include "include/ports/SkFontMgr_fontconfig.h"
#include "include/ports/SkFontScanner_FreeType.h"
#endif
#include "modules/skunicode/include/SkUnicode_icu.h"

namespace vellum::render {

const sk_sp<SkFontMgr>& shared_font_manager() {
#ifdef _WIN32
    static const sk_sp<SkFontMgr> manager =
        with_bundled_fonts(SkFontMgr_New_Custom_Directory(bundled_fonts_folder().string().c_str()));
#else
    static const sk_sp<SkFontMgr> manager =
        with_bundled_fonts(SkFontMgr_New_FontConfig(/*fc=*/nullptr, SkFontScanner_Make_FreeType()));
#endif
    return manager;
}

const sk_sp<skia::textlayout::FontCollection>& shared_font_collection() {
    static const sk_sp<skia::textlayout::FontCollection> collection = [] {
        auto fonts = sk_make_sp<skia::textlayout::FontCollection>();
        fonts->setDefaultFontManager(shared_font_manager());
        return fonts;
    }();
    return collection;
}

const sk_sp<SkUnicode>& shared_unicode() {
    static const sk_sp<SkUnicode> unicode = SkUnicodes::ICU::Make();
    return unicode;
}

const std::string& preferred_sans() {
    static const std::string family = "Inter";
    return family;
}

const std::string& preferred_mono() {
    static const std::string family = "JetBrains Mono";
    return family;
}

const std::string& preferred_serif() {
    static const std::string family = "Source Serif 4";
    return family;
}

SkFont family_font(const std::string& family, float size) {
    static std::string cached;
    static sk_sp<SkTypeface> face;
    if (cached != family || !face) {
        cached = family;
        face = shared_font_manager()->matchFamilyStyle(family.c_str(), SkFontStyle::Normal());
    }
    SkFont font(face, size);
    font.setSubpixel(true);
    font.setEdging(SkFont::Edging::kAntiAlias);
    font.setHinting(SkFontHinting::kSlight);
    return font;
}

SkFont ui_font(float size, bool strong) {
    static const auto face = [](SkFontStyle::Weight weight) {
        return shared_font_manager()->matchFamilyStyle(
            preferred_sans().c_str(),
            SkFontStyle(weight, SkFontStyle::kNormal_Width, SkFontStyle::kUpright_Slant));
    };
    static const sk_sp<SkTypeface> regular = face(SkFontStyle::kNormal_Weight);
    static const sk_sp<SkTypeface> semibold = face(SkFontStyle::kSemiBold_Weight);
    SkFont font(strong ? semibold : regular, size);
    font.setSubpixel(true);
    font.setEdging(SkFont::Edging::kAntiAlias);
    font.setHinting(SkFontHinting::kSlight);
    return font;
}

}  // namespace vellum::render
