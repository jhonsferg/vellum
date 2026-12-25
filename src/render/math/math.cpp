// SPDX-License-Identifier: MIT
#include "render/math/math.h"

#include "platform/paths.h"

#ifndef VELLUM_ENABLE_MATH

namespace vellum::render::math {
std::optional<Formula> build(std::string_view /*tex*/, float /*size*/, SkColor /*color*/,
                             bool /*display*/, float /*max_width*/) {
    return std::nullopt;
}
}  // namespace vellum::render::math

#else

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "front/packages.h"
#include "graphic/graphic.h"
#include "graphic/graphic_recorder.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkPaint.h"
#include "include/core/SkPath.h"
#include "include/core/SkPathBuilder.h"
#include "include/core/SkPictureRecorder.h"
#include "microtex.h"
#include "render/fonts.h"
#include "render/render.h"
#include "unimath/font_src.h"

namespace {

// Text MicroTeX does not draw with the math font (e.g. inside \text).
SkFont text_font(int style, float size) {
    const auto bits = static_cast<unsigned>(style);
    const bool bold = (bits & static_cast<unsigned>(microtex::FontStyle::bf)) != 0;
    const bool italic = (bits & static_cast<unsigned>(microtex::FontStyle::it)) != 0;
    // One system lookup per style, not per measurement.
    static sk_sp<SkTypeface> cache[4];
    sk_sp<SkTypeface>& face = cache[(bold ? 1 : 0) + (italic ? 2 : 0)];
    if (!face) {
        const SkFontStyle wanted(bold ? SkFontStyle::kBold_Weight : SkFontStyle::kNormal_Weight,
                                 SkFontStyle::kNormal_Width,
                                 italic ? SkFontStyle::kItalic_Slant : SkFontStyle::kUpright_Slant);
        face = vellum::render::shared_font_manager()->matchFamilyStyle("serif", wanted);
    }
    SkFont font(face, size);
    font.setSubpixel(true);
    return font;
}

}  // namespace

// MicroTeX leaves these two measurements to whoever integrates it.
namespace microtex {

float measure_cached_text_width(const std::string& text, int style, float size) {
    return text_font(style, size).measureText(text.data(), text.size(), SkTextEncoding::kUTF8);
}

float measure_glyph_advance(const std::string& /*font*/, u16 /*glyph*/, float size) {
    return size * 0.5F;  // only affects reflowed text
}

}  // namespace microtex

namespace vellum::render::math {

namespace {

constexpr size_t kMaxSource = 4000;
constexpr float kMaxWidth = 8000.0F;
constexpr float kMaxHeight = 4000.0F;

class Text : public microtex::TextLayout {
   public:
    Text(std::string text, microtex::FontStyle style, float size)
        : text_(std::move(text)), style_(static_cast<int>(style)), size_(size) {}

    void getBounds(microtex::Rect& bounds) override {
        const SkFont font = text_font(style_, size_);
        SkFontMetrics metrics;
        font.getMetrics(&metrics);
        bounds.x = 0;
        bounds.y = metrics.fAscent;
        bounds.w = font.measureText(text_.data(), text_.size(), SkTextEncoding::kUTF8);
        bounds.h = metrics.fDescent - metrics.fAscent;
    }
    void draw(microtex::Graphics2D& g2, float x, float y) override {
        static_cast<microtex::Graphics2D_Recorder&>(g2).drawTextRun(text_, x, y, style_, size_);
    }

   private:
    std::string text_;
    int style_;
    float size_;
};

class Factory : public microtex::PlatformFactory {
   public:
    microtex::sptr<microtex::Font> createFont(const std::string& file) override {
        return std::make_shared<microtex::RecordedFont>(file);
    }
    microtex::sptr<microtex::TextLayout> createTextLayout(const std::string& text,
                                                          microtex::FontStyle style,
                                                          float size) override {
        return std::make_shared<Text>(text, style, size);
    }
};

std::string read_all(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    return text.str();
}

// Folder with the math font and the LaTeX packages.
std::filesystem::path resources() {
    namespace fs = std::filesystem;
    std::error_code error;
    std::vector<fs::path> candidates;
    if (const char* from_env = std::getenv("VELLUM_MATH_DIR")) {
        candidates.emplace_back(from_env);
    }
    const fs::path self = platform::executable_folder();
    if (!self.empty()) {
        candidates.push_back(self / "math");  // Windows installation
        candidates.push_back(self / "../share/vellum/math");
    }
    candidates.emplace_back(VELLUM_MATH_SOURCE_DIR);
    for (const fs::path& dir : candidates) {
        if (fs::exists(dir / "lm-math/latinmodern-math.otf", error)) {
            return dir;
        }
    }
    return {};
}

// Loads the font and the packages the first time there is a formula.
bool initialize() {
    static const bool ready = [] {
        namespace fs = std::filesystem;
        const fs::path dir = resources();
        if (dir.empty()) {
            std::fprintf(stderr, "vellum: faltan los recursos de fórmulas\n");
            return false;
        }
        try {
            microtex::PlatformFactory::registerFactory("vellum", std::make_unique<Factory>());
            microtex::PlatformFactory::activate("vellum");
            const microtex::FontSrcOtf font((dir / "lm-math/latinmodern-math.otf").string());
            microtex::MicroTeX::init(font);
            microtex::MicroTeX::setRenderGlyphUsePath(true);
            microtex::front::setPrelude(read_all(dir / "tex/prelude.tex"));
            std::error_code error;
            for (const auto& entry : fs::directory_iterator(dir / "tex", error)) {
                if (entry.path().extension() == ".sty") {
                    microtex::front::registerPackage(entry.path().stem().string(),
                                                     read_all(entry.path()));
                }
            }
            return true;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "vellum: no se pudieron preparar las fórmulas: %s\n", e.what());
            return false;
        }
    }();
    return ready;
}

SkPath path_of(const std::vector<microtex::DrawRecord::PathSegment>& segments) {
    using Segment = microtex::DrawRecord::PathSegment;
    SkPathBuilder path;
    for (const Segment& s : segments) {
        const float* c = s.coords;
        switch (s.cmd) {
            case Segment::MOVE:
                path.moveTo(c[0], c[1]);
                break;
            case Segment::LINE_TO:
                path.lineTo(c[0], c[1]);
                break;
            case Segment::CUBIC:
                path.cubicTo(c[0], c[1], c[2], c[3], c[4], c[5]);
                break;
            case Segment::QUAD:
                path.quadTo(c[0], c[1], c[2], c[3]);
                break;
            case Segment::CLOSE:
                path.close();
                break;
        }
    }
    return path.detach();
}

// The recorder coordinates come already transformed.
void replay(SkCanvas* canvas, const std::vector<microtex::DrawRecord>& records) {
    using Record = microtex::DrawRecord;
    for (const Record& r : records) {
        SkPaint paint;
        paint.setAntiAlias(true);
        paint.setColor(static_cast<SkColor>(r.col));
        const bool stroked = r.type == Record::LINE || r.type == Record::RECT ||
                             r.type == Record::ROUND_RECT || r.type == Record::STROKE_PATH;
        if (stroked) {
            paint.setStyle(SkPaint::kStroke_Style);
            paint.setStrokeWidth(r.line_width);
        }
        const SkRect box = SkRect::MakeXYWH(r.x, r.y, r.width, r.height);
        switch (r.type) {
            case Record::PATH:
            case Record::STROKE_PATH:
                canvas->drawPath(path_of(r.path_segments), paint);
                break;
            case Record::LINE:
                canvas->drawLine(r.x1, r.y1, r.x2, r.y2, paint);
                break;
            case Record::RECT:
            case Record::FILL_RECT:
                canvas->drawRect(box, paint);
                break;
            case Record::ROUND_RECT:
            case Record::FILL_ROUND_RECT:
                canvas->drawRoundRect(box, r.rx, r.ry, paint);
                break;
            case Record::TEXT:
                canvas->save();
                canvas->rotate(-r.rotation * 57.29578F, r.x, r.y);
                canvas->drawSimpleText(r.text.data(), r.text.size(), SkTextEncoding::kUTF8, r.x,
                                       r.y, text_font(r.font_style, r.font_size), paint);
                canvas->restore();
                break;
            default:
                break;  // glyphs (requested as paths), marks and images
        }
    }
}

}  // namespace

std::optional<Formula> build(std::string_view tex, float size, SkColor color, bool display,
                             float max_width) {
    if (tex.empty() || tex.size() > kMaxSource || !initialize()) {
        return std::nullopt;
    }
    try {
        const std::string source(tex);
        const std::unique_ptr<microtex::Render> render(microtex::MicroTeX::parse(
            source, std::max(max_width, 100.0F), size, size / 4.0F, color, false,
            {true, display ? microtex::TexStyle::display : microtex::TexStyle::text}));
        if (render == nullptr) {
            return std::nullopt;
        }
        // One pixel of air: some glyphs stick out of their box.
        constexpr float kPad = 1.0F;
        const float width = static_cast<float>(render->getWidth()) + (2.0F * kPad);
        const float height = static_cast<float>(render->getHeight()) + (2.0F * kPad);
        if (!(width > 2.0F * kPad) || width > kMaxWidth || height > kMaxHeight) {
            return std::nullopt;
        }
        microtex::Graphics2D_Recorder recorded;
        render->draw(recorded, static_cast<int>(kPad), static_cast<int>(kPad));
        SkPictureRecorder recorder;
        replay(recorder.beginRecording(SkRect::MakeWH(width, height)), recorded.records());
        return Formula{recorder.finishRecordingAsPicture(), width, height,
                       kPad + (render->getBaseline() * static_cast<float>(render->getHeight()))};
    } catch (const std::exception&) {
        return std::nullopt;
    }
}

}  // namespace vellum::render::math

#endif
