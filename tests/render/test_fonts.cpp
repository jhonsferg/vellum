// SPDX-License-Identifier: MIT
#include <catch2/catch_test_macros.hpp>
#include <string>

#include "include/core/SkString.h"
#include "include/core/SkTypeface.h"
#include "render/fonts.h"

using vellum::render::shared_font_manager;

namespace {

std::string family_of(const sk_sp<SkTypeface>& face) {
    SkString name;
    if (face) {
        face->getFamilyName(&name);
    }
    return name.c_str();
}

}  // namespace

TEST_CASE("Las fuentes salen de las incluidas, no del sistema", "[fonts]") {
    const auto match = [](const char* family, const SkFontStyle& style = SkFontStyle::Normal()) {
        return shared_font_manager()->matchFamilyStyle(family, style);
    };
    CHECK(family_of(match("Inter")) == "Inter");
    CHECK(family_of(match("sans-serif")) == "Inter");
    CHECK(family_of(match("Verdana")) == "Inter");
    CHECK(family_of(match("monospace")) == "JetBrains Mono");
    CHECK(family_of(match("serif")) == "Source Serif 4");
    CHECK(match("Inter", SkFontStyle::Bold())->fontStyle().weight() == SkFontStyle::kBold_Weight);
    CHECK(match("Inter", SkFontStyle::Italic())->fontStyle().slant() !=
          SkFontStyle::kUpright_Slant);

    const auto emoji = shared_font_manager()->matchFamilyStyleCharacter(
        "Inter", SkFontStyle::Normal(), nullptr, 0, 0x1F680);
    CHECK(family_of(emoji) == "Noto Color Emoji");

    // Chinese, Arabic, Hebrew, Hindi, Thai and Korean without system fonts.
    for (const SkUnichar character : {0x4E2D, 0x0639, 0x05D0, 0x0915, 0x0E01, 0xD55C}) {
        const auto face = shared_font_manager()->matchFamilyStyleCharacter(
            "Inter", SkFontStyle::Normal(), nullptr, 0, character);
        CHECK(family_of(face).starts_with("Noto Sans"));
    }
}
