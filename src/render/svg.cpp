// SPDX-License-Identifier: MIT
// Compiled without AddressSanitizer: with it, the Skia headers add fields to
// these classes and they no longer match the library (see CMakeLists.txt).
#include "render/svg.h"

#include <cmath>

#include "include/core/SkCanvas.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "modules/skshaper/utils/FactoryHelpers.h"
#include "modules/svg/include/SkSVGDOM.h"
#include "modules/svg/include/SkSVGRenderContext.h"
#include "modules/svg/include/SkSVGSVG.h"
#include "render/fonts.h"

namespace vellum::render::svg {

namespace {

sk_sp<SkSVGDOM> make_dom(const SkData& data) {
    SkMemoryStream stream(data.data(), data.size());
    return SkSVGDOM::Builder()
        .setFontManager(shared_font_manager())
        .setTextShapingFactory(SkShapers::BestAvailable())
        .make(stream);
}

}  // namespace

std::optional<SkSize> measure(const SkData& data) {
    const sk_sp<SkSVGDOM> dom = make_dom(data);
    if (!dom || dom->getRoot() == nullptr) {
        return std::nullopt;
    }
    const SkSVGLengthContext context(SkSize::Make(800, 600));
    SkSize size = dom->getRoot()->intrinsicSize(context);
    if (size.isEmpty()) {
        const auto& view = dom->getRoot()->getViewBox();
        size = view ? SkSize::Make(view->width(), view->height()) : SkSize::Make(300, 150);
    }
    return size;
}

sk_sp<SkImage> rasterize(const SkData& data, SkSize natural, float width, float height) {
    const sk_sp<SkSVGDOM> dom = make_dom(data);
    const sk_sp<SkSurface> surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(
        static_cast<int>(std::ceil(width)), static_cast<int>(std::ceil(height))));
    if (!dom || !surface) {
        return nullptr;
    }
    surface->getCanvas()->scale(width / natural.width(), height / natural.height());
    dom->setContainerSize(natural);
    dom->render(surface->getCanvas());
    return surface->makeImageSnapshot();
}

}  // namespace vellum::render::svg
