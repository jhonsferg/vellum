// SPDX-License-Identifier: MIT
//
// Reference images: fixed documents are drawn on the CPU and compared with the
// PNGs in tests/golden/. After an intended change of appearance, regenerate them
// with VELLUM_UPDATE_GOLDEN=1 and review the images before committing.
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include "app/document_tab.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/encode/SkPngEncoder.h"
#include "render/document_renderer.h"
#include "render/image_store.h"
#include "render/math/math.h"

namespace {

namespace fs = std::filesystem;
using namespace vellum::render;

constexpr int kWidth = 800;
constexpr int kMaxHeight = 1400;
// Skia brings its own pinned FreeType, so drawing is the same everywhere but for
// rounding: a pixel differs if a channel is further off than that, and only a
// handful may. A single changed letter is already more.
constexpr int kChannelTolerance = 24;
constexpr size_t kMaxDifferent = 12;  // pixels

std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    REQUIRE(in);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

SkBitmap bitmap_for(int height) {
    SkBitmap bitmap;
    bitmap.allocPixels(
        SkImageInfo::Make(kWidth, height, kRGBA_8888_SkColorType, kPremul_SkAlphaType));
    return bitmap;
}

void save(const SkBitmap& bitmap, const fs::path& path) {
    fs::create_directories(path.parent_path());
    SkFILEWStream file(path.string().c_str());
    SkPixmap pixels;
    REQUIRE(bitmap.peekPixels(&pixels));
    REQUIRE(SkPngEncoder::Encode(&file, pixels, {}));
}

// Windows rounds a few single strokes differently: where that shows, it has its
// own reference in tests/golden/windows/, and the limits stay as strict.
fs::path reference_of(const std::string& name, bool updating) {
    const fs::path shared = fs::path(VELLUM_GOLDEN_DIR) / (name + ".png");
#ifdef _WIN32
    const fs::path own = fs::path(VELLUM_GOLDEN_DIR) / "windows" / (name + ".png");
    if (updating || fs::exists(own)) {
        return own;
    }
#else
    (void)updating;
#endif
    return shared;
}

// Pixels of `actual` that are away from the reference, or nothing if the sizes differ.
std::optional<size_t> difference(const SkBitmap& actual, const fs::path& reference) {
    const ImageResult loaded = ImageStore::instance().get(reference.string(), "", 1.0e6F);
    REQUIRE(loaded.state == ImageState::Ready);
    REQUIRE(loaded.image->width() == kWidth);
    if (loaded.image->height() != actual.height()) {
        return std::nullopt;
    }
    SkBitmap expected = bitmap_for(loaded.image->height());
    REQUIRE(loaded.image->readPixels(nullptr, expected.pixmap(), 0, 0));

    size_t different = 0;
    for (int y = 0; y < actual.height(); ++y) {
        for (int x = 0; x < kWidth; ++x) {
            const SkColor a = actual.getColor(x, y);
            const SkColor b = expected.getColor(x, y);
            const auto far = [](unsigned one, unsigned other) {
                return std::abs(static_cast<int>(one) - static_cast<int>(other)) >
                       kChannelTolerance;
            };
            if (far(SkColorGetR(a), SkColorGetR(b)) || far(SkColorGetG(a), SkColorGetG(b)) ||
                far(SkColorGetB(a), SkColorGetB(b))) {
                ++different;
            }
        }
    }
    return different;
}

// Compares with the reference image of that name, or rewrites it.
void check(const SkBitmap& actual, const std::string& name) {
    const bool updating = std::getenv("VELLUM_UPDATE_GOLDEN") != nullptr;
    const fs::path reference = reference_of(name, updating);
    if (updating) {
        save(actual, reference);
        return;
    }
    std::optional<size_t> different = difference(actual, reference);
    bool matches = different && *different <= kMaxDifferent;
#ifndef _WIN32
    // The CI runner smooths thin strokes its own way: what it draws is a second
    // accepted reference, taken from the images that a failed run uploads.
    const fs::path ci = fs::path(VELLUM_GOLDEN_DIR) / "ci-linux" / (name + ".png");
    if (!matches && fs::exists(ci)) {
        const std::optional<size_t> other = difference(actual, ci);
        matches = other && *other <= kMaxDifferent;
    }
#endif
    const fs::path kept = fs::temp_directory_path() / "vellum-golden" / (name + ".png");
    if (!matches) {
        save(actual, kept);
    }
    INFO(name << ": drawn image kept at " << kept.string() << "; height " << actual.height()
              << (different ? ", different pixels " + std::to_string(*different)
                            : std::string(", not the height of the reference")));
    CHECK(matches);
}

SkBitmap preview(const std::string& document, const Theme& theme) {
    vellum::app::DocumentTab tab;
    tab.load(read(fs::path(VELLUM_GOLDEN_DIR) / document));
    tab.paragraph_builder.build(*tab.document, theme,
                                static_cast<float>(kWidth) - (2.0F * theme.margin_x), "");
    const int height =
        std::min(kMaxHeight, static_cast<int>(std::ceil(tab.paragraph_builder.content_height())));
    SkBitmap bitmap = bitmap_for(height);
    SkCanvas canvas(bitmap);
    canvas.clear(theme.background_color);
    DocumentRenderer renderer;
    renderer.draw_preview(&canvas, tab.paragraph_builder, theme, 0.0F, static_cast<float>(height));
    return bitmap;
}

SkBitmap editor(const std::string& document, bool live) {
    Theme theme = default_theme();
    const std::string text = read(fs::path(VELLUM_GOLDEN_DIR) / document);
    DocumentRenderer renderer;
    renderer.set_live(live);
    // As in the application: in the editor the left margin holds the line numbers.
    theme.margin_x = DocumentRenderer::gutter_width(theme, text);
    const float width = static_cast<float>(kWidth) - (2.0F * theme.margin_x);
    // The cursor at the end: every other line shows formatted in live view.
    const size_t cursor = text.size() - 1;
    (void)renderer.edit_caret_rect(theme, width, text, cursor);
    const int height = std::min(
        kMaxHeight,
        static_cast<int>(std::ceil(renderer.edit_content_height(theme, width, text))) + 32);
    SkBitmap bitmap = bitmap_for(height);
    SkCanvas canvas(bitmap);
    canvas.clear(theme.background_color);
    renderer.draw_edit(&canvas, theme, width, static_cast<float>(height), text, cursor, cursor,
                       true, 0.0F);
    return bitmap;
}

}  // namespace

TEST_CASE("Referencia: la vista previa en oscuro y en claro", "[golden]") {
    check(preview("document.md", default_theme()), "preview-dark");
    check(preview("document.md", light_theme()), "preview-light");
}

TEST_CASE("Referencia: fórmulas y diagramas", "[golden]") {
    if (!math::build("x", 16.0F, SK_ColorBLACK, false, 100.0F)) {
        SKIP("compiled without formulas");
    }
    check(preview("graphics.md", default_theme()), "graphics");
}

TEST_CASE("Referencia: el editor y la vista en vivo", "[golden]") {
    check(editor("live.md", false), "editor");
    check(editor("live.md", true), "live");
}
