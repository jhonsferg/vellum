// SPDX-License-Identifier: MIT
#include "ui/style.h"

#include <algorithm>

#include "include/core/SkBlurTypes.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkFont.h"
#include "include/core/SkFontMetrics.h"
#include "include/core/SkMaskFilter.h"
#include "render/theme.h"

namespace vellum::ui {

namespace {
constexpr float kFadeMs = 120.0F;
constexpr float kFadeRise = 4.0F;
}  // namespace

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
    paint.setStrokeCap(SkPaint::kRound_Cap);
    paint.setStrokeJoin(SkPaint::kRound_Join);
    return paint;
}

float text_width(const SkFont& font, std::string_view value) {
    return font.measureText(value.data(), value.size(), SkTextEncoding::kUTF8);
}

void text(SkCanvas* canvas, std::string_view value, float x, float baseline, const SkFont& font,
          SkColor color) {
    canvas->drawSimpleText(value.data(), value.size(), SkTextEncoding::kUTF8, x, baseline, font,
                           fill(color));
}

float centered_baseline(const SkFont& font, float center) {
    SkFontMetrics metrics;
    font.getMetrics(&metrics);
    const float caps = metrics.fCapHeight > 0.0F ? metrics.fCapHeight : -metrics.fAscent * 0.72F;
    return center + (caps / 2.0F);
}

void panel(SkCanvas* canvas, const SkRect& box, const render::Theme& theme, float radius) {
    // Two shadows: a wide soft one and another close to the edge. The GPU solves the
    // blur of a rounded rectangle without an intermediate texture.
    SkPaint shadow = fill(theme.shadow_color);
    shadow.setMaskFilter(SkMaskFilter::MakeBlur(kNormal_SkBlurStyle, 9.0F));
    canvas->drawRoundRect(box.makeOffset(0.0F, 7.0F), radius, radius, shadow);
    shadow.setMaskFilter(SkMaskFilter::MakeBlur(kNormal_SkBlurStyle, 2.0F));
    canvas->drawRoundRect(box.makeOffset(0.0F, 1.5F), radius, radius, shadow);
    canvas->drawRoundRect(box, radius, radius, fill(theme.popup_color));
    canvas->drawRoundRect(box.makeInset(0.5F, 0.5F), radius, radius,
                          stroke(theme.popup_border_color));
}

void highlight(SkCanvas* canvas, const SkRect& box, SkColor color, float radius) {
    canvas->drawRoundRect(box, radius, radius, fill(color));
}

float Fade::progress() const {
    const float elapsed = std::chrono::duration<float, std::milli>(Clock::now() - started_).count();
    const float t = std::clamp(elapsed / kFadeMs, 0.0F, 1.0F);
    const float left = 1.0F - t;
    return 1.0F - (left * left * left);
}

void begin_fade(SkCanvas* canvas, const SkRect& bounds, const Fade& fade) {
    const float t = fade.progress();
    if (t >= 1.0F) {
        canvas->save();
        return;
    }
    const SkRect room = bounds.makeOutset(32.0F, 32.0F);
    canvas->saveLayerAlphaf(&room, t);
    canvas->translate(0.0F, (t - 1.0F) * kFadeRise);
}

}  // namespace vellum::ui
