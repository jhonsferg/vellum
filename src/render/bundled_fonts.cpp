// SPDX-License-Identifier: MIT
#include "render/bundled_fonts.h"

#include <array>
#include <cstdlib>
#include <mutex>
#include <string_view>
#include <system_error>

#include "include/core/SkData.h"
#include "include/core/SkStream.h"
#include "include/core/SkString.h"
#include "include/core/SkTypeface.h"
#include "platform/paths.h"

namespace vellum::render {

namespace fs = std::filesystem;

namespace {

struct File {
    const char* family;
    int weight;
    bool italic;
    const char* path;
};

constexpr std::array kFiles{
    File{"Inter", 400, false, "inter/Inter-Regular.ttf"},
    File{"Inter", 400, true, "inter/Inter-Italic.ttf"},
    File{"Inter", 600, false, "inter/Inter-SemiBold.ttf"},
    File{"Inter", 700, false, "inter/Inter-Bold.ttf"},
    File{"Inter", 700, true, "inter/Inter-BoldItalic.ttf"},
    File{"JetBrains Mono", 400, false, "jetbrains-mono/JetBrainsMono-Regular.ttf"},
    File{"JetBrains Mono", 400, true, "jetbrains-mono/JetBrainsMono-Italic.ttf"},
    File{"JetBrains Mono", 700, false, "jetbrains-mono/JetBrainsMono-Bold.ttf"},
    File{"JetBrains Mono", 700, true, "jetbrains-mono/JetBrainsMono-BoldItalic.ttf"},
    File{"Source Serif 4", 400, false, "source-serif/SourceSerif4-Regular.ttf"},
    File{"Source Serif 4", 400, true, "source-serif/SourceSerif4-It.ttf"},
    File{"Source Serif 4", 700, false, "source-serif/SourceSerif4-Bold.ttf"},
    File{"Source Serif 4", 700, true, "source-serif/SourceSerif4-BoldIt.ttf"},
    File{"Noto Color Emoji", 400, false, "noto-emoji/NotoColorEmoji.ttf"},
    File{"Noto Sans Symbols 2", 400, false, "noto-symbols/NotoSansSymbols2-Regular.ttf"},
    File{"Noto Sans Arabic", 400, false, "noto-arabic/NotoSansArabic-Regular.ttf"},
    File{"Noto Sans Hebrew", 400, false, "noto-hebrew/NotoSansHebrew-Regular.ttf"},
    File{"Noto Sans Devanagari", 400, false, "noto-devanagari/NotoSansDevanagari-Regular.ttf"},
    File{"Noto Sans Bengali", 400, false, "noto-bengali/NotoSansBengali-Regular.ttf"},
    File{"Noto Sans Thai", 400, false, "noto-thai/NotoSansThai-Regular.ttf"},
    File{"Noto Sans CJK SC", 400, false, "noto-cjk/NotoSansCJKsc-Regular.otf"},
};

// Where a character missing from the requested family is looked for, in order.
constexpr std::array kFallbacks{"Inter",
                                "JetBrains Mono",
                                "Noto Color Emoji",
                                "Source Serif 4",
                                "Noto Sans Symbols 2",
                                "Noto Sans Arabic",
                                "Noto Sans Hebrew",
                                "Noto Sans Devanagari",
                                "Noto Sans Bengali",
                                "Noto Sans Thai",
                                "Noto Sans CJK SC"};

// Generic names and those SVG files usually ask for.
std::string_view canonical(std::string_view name) {
    constexpr std::array sans{"sans-serif", "sans",    "system-ui",  "Arial",
                              "Helvetica",  "Verdana", "DejaVu Sans"};
    constexpr std::array serif{"serif", "Times", "Times New Roman", "Georgia"};
    constexpr std::array mono{"monospace", "Courier", "Courier New", "Consolas"};
    for (const char* alias : sans) {
        if (name == alias) {
            return "Inter";
        }
    }
    for (const char* alias : serif) {
        if (name == alias) {
            return "Source Serif 4";
        }
    }
    for (const char* alias : mono) {
        if (name == alias) {
            return "JetBrains Mono";
        }
    }
    for (const File& file : kFiles) {
        if (name == file.family) {
            return file.family;
        }
    }
    return {};
}

int distance(const File& file, const SkFontStyle& wanted) {
    const bool italic = wanted.slant() != SkFontStyle::kUpright_Slant;
    return std::abs(file.weight - wanted.weight()) + (file.italic == italic ? 0 : 1000);
}

class Manager;

class Family : public SkFontStyleSet {
   public:
    Family(const Manager* manager, std::string_view name) : manager_(manager), name_(name) {}
    int count() override;
    void getStyle(int index, SkFontStyle* style, SkString* label) override;
    sk_sp<SkTypeface> createTypeface(int index) override;
    sk_sp<SkTypeface> matchStyle(const SkFontStyle& pattern) override;

   private:
    [[nodiscard]] size_t file_at(int index) const;
    const Manager* manager_;  // lives as long as the process
    std::string_view name_;
};

class Manager : public SkFontMgr {
   public:
    explicit Manager(sk_sp<SkFontMgr> system) : system_(std::move(system)) {}

    // Each file is opened the first time it is needed.
    [[nodiscard]] sk_sp<SkTypeface> load(size_t index) const {
        const std::scoped_lock lock(mutex_);
        if (!tried_[index]) {
            tried_[index] = true;
            const fs::path path = bundled_fonts_folder() / kFiles[index].path;
            faces_[index] = system_->makeFromFile(path.string().c_str());
        }
        return faces_[index];
    }

    [[nodiscard]] sk_sp<SkTypeface> closest(std::string_view family,
                                            const SkFontStyle& style) const {
        size_t best = kFiles.size();
        for (size_t i = 0; i < kFiles.size(); ++i) {
            if (family == kFiles[i].family &&
                (best == kFiles.size() ||
                 distance(kFiles[i], style) < distance(kFiles[best], style))) {
                best = i;
            }
        }
        return best == kFiles.size() ? nullptr : load(best);
    }

   protected:
    int onCountFamilies() const override { return system_->countFamilies(); }
    void onGetFamilyName(int index, SkString* name) const override {
        system_->getFamilyName(index, name);
    }
    sk_sp<SkFontStyleSet> onCreateStyleSet(int index) const override {
        return system_->createStyleSet(index);
    }
    sk_sp<SkFontStyleSet> onMatchFamily(const char name[]) const override {
        const std::string_view own = name == nullptr ? "Inter" : canonical(name);
        if (!own.empty() && closest(own, SkFontStyle::Normal())) {
            return sk_make_sp<Family>(this, own);
        }
        return system_->matchFamily(name);
    }
    sk_sp<SkTypeface> onMatchFamilyStyle(const char name[],
                                         const SkFontStyle& style) const override {
        const std::string_view own = name == nullptr ? "Inter" : canonical(name);
        if (!own.empty()) {
            if (sk_sp<SkTypeface> face = closest(own, style)) {
                return face;
            }
        }
        return system_->matchFamilyStyle(name, style);
    }
    sk_sp<SkTypeface> onMatchFamilyStyleCharacter(const char name[], const SkFontStyle& style,
                                                  const char* bcp47[], int bcp47_count,
                                                  SkUnichar character) const override {
        const std::string_view asked = name == nullptr ? std::string_view() : canonical(name);
        const auto with_glyph = [&](std::string_view family) -> sk_sp<SkTypeface> {
            sk_sp<SkTypeface> face = closest(family, style);
            return face && face->unicharToGlyph(character) != 0 ? face : nullptr;
        };
        if (!asked.empty()) {
            if (sk_sp<SkTypeface> face = with_glyph(asked)) {
                return face;
            }
        }
        for (const char* family : kFallbacks) {
            if (sk_sp<SkTypeface> face = with_glyph(family)) {
                return face;
            }
        }
        return system_->matchFamilyStyleCharacter(name, style, bcp47, bcp47_count, character);
    }
    sk_sp<SkTypeface> onMakeFromData(sk_sp<SkData> data, int index) const override {
        return system_->makeFromData(std::move(data), index);
    }
    sk_sp<SkTypeface> onMakeFromStreamIndex(std::unique_ptr<SkStreamAsset> stream,
                                            int index) const override {
        return system_->makeFromStream(std::move(stream), index);
    }
    sk_sp<SkTypeface> onMakeFromStreamArgs(std::unique_ptr<SkStreamAsset> stream,
                                           const SkFontArguments& arguments) const override {
        return system_->makeFromStream(std::move(stream), arguments);
    }
    sk_sp<SkTypeface> onMakeFromFile(const char path[], int index) const override {
        return system_->makeFromFile(path, index);
    }
    sk_sp<SkTypeface> onLegacyMakeTypeface(const char name[], SkFontStyle style) const override {
        if (sk_sp<SkTypeface> face = onMatchFamilyStyle(name, style)) {
            return face;
        }
        return system_->legacyMakeTypeface(name, style);
    }

   private:
    sk_sp<SkFontMgr> system_;
    mutable std::mutex mutex_;
    mutable std::array<sk_sp<SkTypeface>, kFiles.size()> faces_{};
    mutable std::array<bool, kFiles.size()> tried_{};
};

size_t Family::file_at(int index) const {
    for (size_t i = 0; i < kFiles.size(); ++i) {
        if (name_ == kFiles[i].family && index-- == 0) {
            return i;
        }
    }
    return 0;
}

int Family::count() {
    int total = 0;
    for (const File& file : kFiles) {
        total += name_ == file.family ? 1 : 0;
    }
    return total;
}

void Family::getStyle(int index, SkFontStyle* style, SkString* label) {
    const File& file = kFiles[file_at(index)];
    if (style != nullptr) {
        *style =
            SkFontStyle(file.weight, SkFontStyle::kNormal_Width,
                        file.italic ? SkFontStyle::kItalic_Slant : SkFontStyle::kUpright_Slant);
    }
    if (label != nullptr) {
        label->reset();
    }
}

sk_sp<SkTypeface> Family::createTypeface(int index) { return manager_->load(file_at(index)); }

sk_sp<SkTypeface> Family::matchStyle(const SkFontStyle& pattern) {
    return manager_->closest(name_, pattern);
}

}  // namespace

const fs::path& bundled_fonts_folder() {
    static const fs::path folder = [] {
        const fs::path beside = platform::executable_folder();
        for (const fs::path& candidate :
             {beside / "fonts", beside.parent_path() / "share" / "vellum" / "fonts"}) {
            std::error_code error;
            if (fs::exists(candidate / kFiles.front().path, error)) {
                return candidate;
            }
        }
        return fs::path(VELLUM_BUNDLED_FONTS_DIR);
    }();
    return folder;
}

sk_sp<SkFontMgr> with_bundled_fonts(sk_sp<SkFontMgr> system) {
    return sk_make_sp<Manager>(std::move(system));
}

}  // namespace vellum::render
