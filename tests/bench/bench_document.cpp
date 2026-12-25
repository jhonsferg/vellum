// SPDX-License-Identifier: MIT
//
// Windowless benchmark: parsing, layout, painting (raster), editing and heap
// growth after many repetitions.
#ifdef _WIN32
#include <windows.h>
// windows.h must come first.
#include <psapi.h>
#else
#include <malloc.h>
#endif

#include <chrono>
#include <cstdio>
#include <string>

#include "app/document_tab.h"
#include "include/core/SkCanvas.h"
#include "include/core/SkSurface.h"
#include "render/document_renderer.h"

namespace {

std::string make_document(int sections) {
    std::string out;
    for (int i = 0; i < sections; ++i) {
        const std::string n = std::to_string(i);
        out += "## Sección " + n +
               "\n\nPárrafo con **negrita**, *cursiva*, `código` y un [enlace](https://a.b/" + n +
               ") que ocupa algo más de una línea para forzar el ajuste de texto.\n\n" +
               "- uno\n- dos\n  - tres\n\n| a | b |\n|---|---|\n| 1 | 2 |\n\n" +
               "```cpp\nint main() { return " + n + "; }\n```\n\n";
    }
    return out;
}

template <typename F>
double milliseconds(F&& work) {
    const auto start = std::chrono::steady_clock::now();
    work();
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start)
        .count();
}

// Heap in use with glibc; on Windows, the private bytes of the whole process.
double heap_mib() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX info{};
    GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&info),
                         sizeof(info));
    return static_cast<double>(info.PrivateUsage) / (1024.0 * 1024.0);
#else
    const auto info = mallinfo2();
    return static_cast<double>(info.uordblks + info.hblkhd) / (1024.0 * 1024.0);
#endif
}

}  // namespace

int main(int argc, char** argv) {
    const vellum::render::Theme theme;
    vellum::render::DocumentRenderer renderer;
    const sk_sp<SkSurface> surface = SkSurfaces::Raster(SkImageInfo::MakeN32Premul(1280, 720));

    // `vellum_bench --layout`: layout only, in a loop, to use with perf.
    if (argc > 1 && std::string(argv[1]) == "--layout") {
        vellum::app::DocumentTab tab;
        tab.load(make_document(1000));
        for (int i = 0; i < 30; ++i) {
            tab.paragraph_builder.build(*tab.document, theme, 900.0F + static_cast<float>(i));
        }
        return 0;
    }

    for (const int sections : {10, 100, 1000}) {
        const std::string source = make_document(sections);
        const double before = heap_mib();
        vellum::app::DocumentTab tab;
        const double parse = milliseconds([&] { tab.load(source); });
        const double layout =
            milliseconds([&] { tab.paragraph_builder.build(*tab.document, theme, 1232.0F); });
        const double resize =
            milliseconds([&] { tab.paragraph_builder.build(*tab.document, theme, 900.0F); });
        const double reflow =
            milliseconds([&] { (void)tab.paragraph_builder.reflow(theme, 1000.0F); });
        const double unchanged =
            milliseconds([&] { tab.paragraph_builder.update(*tab.document, theme, 1000.0F); });
        {
            vellum::app::DocumentTab lazy;
            lazy.paragraph_builder.set_lazy(true);
            lazy.load(source);
            const double start = heap_mib();
            const double first = milliseconds([&] {
                lazy.paragraph_builder.build(*lazy.document, theme, 1232.0F);
                (void)lazy.paragraph_builder.ensure(0.0F, 720.0F);
            });
            std::printf("      perezoso: primera pantalla %6.1f ms | heap +%5.1f MiB | ", first,
                        heap_mib() - start);
            const double jump = milliseconds([&] {
                (void)lazy.paragraph_builder.ensure(lazy.paragraph_builder.content_height() / 2.0F,
                                                    720.0F);
            });
            std::printf("salto al medio %5.1f ms\n", jump);
        }
        const float total = tab.paragraph_builder.content_height();
        constexpr int kFrames = 200;
        const double draw = milliseconds([&] {
            for (int f = 0; f < kFrames; ++f) {
                renderer.draw_preview(surface->getCanvas(), tab.paragraph_builder, theme,
                                      total * static_cast<float>(f) / kFrames, 720.0F);
            }
        });
        // Editing: one keystroke in the middle of the document and editor repaint.
        renderer.draw_edit(surface->getCanvas(), theme, 1232.0F, 720.0F, tab.text_buffer.content(),
                           0, 0, true, 0.0F);
        constexpr int kKeys = 10;
        const double typing = milliseconds([&] {
            for (int k = 0; k < kKeys; ++k) {
                tab.move_cursor(tab.text_buffer.size() / 2, false);
                tab.insert_text("x");
                renderer.draw_edit(surface->getCanvas(), theme, 1232.0F, 720.0F,
                                   tab.text_buffer.content(), tab.cursor.position,
                                   tab.cursor.position, true, 0.0F);
            }
        });
        std::printf(
            "%5zu KiB %6zu bloques | parse %7.1f ms | layout %7.1f | relayout %7.1f | "
            "frame %6.2f ms | tecla %7.1f ms | heap +%6.1f MiB | recolocar %5.1f ms | sin cambios "
            "%.3f ms\n",
            source.size() / 1024, tab.paragraph_builder.blocks().size(), parse, layout, resize,
            draw / kFrames, typing / kKeys, heap_mib() - before, reflow, unchanged);
    }

    // Leaks: repeating load + layout + paint + destruction must not grow.
    const std::string source = make_document(50);
    const auto cycle = [&] {
        vellum::app::DocumentTab tab;
        tab.load(source);
        tab.paragraph_builder.build(*tab.document, theme, 1232.0F);
        renderer.draw_preview(surface->getCanvas(), tab.paragraph_builder, theme, 0.0F, 720.0F);
    };
    for (int i = 0; i < 20; ++i) {
        cycle();
    }
    const double warm = heap_mib();
    const double cycles = milliseconds([&] {
        for (int i = 0; i < 1000; ++i) {
            cycle();
        }
    });
    std::printf("1000 ciclos abrir/cerrar (%.1f ms c/u): heap %.1f -> %.1f MiB (%+.2f)\n",
                cycles / 1000, warm, heap_mib(), heap_mib() - warm);
    return 0;
}
