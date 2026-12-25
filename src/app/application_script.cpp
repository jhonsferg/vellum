// SPDX-License-Identifier: MIT
// Commands of the test scripts (only with VELLUM_ENABLE_SCRIPTING).
#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include "app/application.h"
#include "include/core/SkBitmap.h"
#include "include/core/SkStream.h"
#include "include/core/SkSurface.h"
#include "include/encode/SkPngEncoder.h"
#include "render/image_store.h"

namespace vellum::app {

void Application::script_command(const std::string& command, const std::string& rest) {
    if (command == "resize") {
        int width = 0;
        int height = 0;
        if (std::sscanf(rest.c_str(), "%d %d", &width, &height) == 2) {
            SDL_SetWindowSize(window_.native_handle(), width, height);
        }
    } else if (command == "minimize") {
        SDL_MinimizeWindow(window_.native_handle());
    } else if (command == "restore") {
        SDL_RestoreWindow(window_.native_handle());
    } else if (command == "bench") {
        bench_frames(std::atoi(rest.c_str()));
    } else if (command == "zoom") {
        set_zoom(static_cast<float>(std::atof(rest.c_str())));
    } else if (command == "answer") {
        scripted_answer_ = std::atoi(rest.c_str());
    } else if (command == "save-to") {
        scripted_path_ = rest;
    } else if (command == "focus") {
        check_external_changes();
    } else if (command == "crash") {
        std::fflush(stdout);
        std::_Exit(3);
    } else if (command == "stats") {
        print_stats(rest);
    }
}

// Walks the document drawing `frames` real frames. `trabajo` (work) is CPU + GPU
// until the GPU finishes; `total` includes presenting (vsync).
void Application::bench_frames(int frames) {
    using Clock = std::chrono::steady_clock;
    std::vector<double> work;
    const float total = active_tab().paragraph_builder.content_height();
    const auto begin = Clock::now();
    for (int i = 0; i < frames; ++i) {
        scroll_to(total * static_cast<float>(i) / static_cast<float>(frames));
        SkSurface* surface = gpu_context_.begin_frame();
        if (surface == nullptr) {
            continue;
        }
        const auto start = Clock::now();
        draw_frame(surface->getCanvas());
        gpu_context_.wait_for_gpu();
        work.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
        gpu_context_.end_frame();
    }
    const double seconds = std::chrono::duration<double>(Clock::now() - begin).count();
    if (work.empty()) {
        return;
    }
    std::ranges::sort(work);
    std::printf(
        "bench: %zu fotogramas %dx%d | trabajo mediana %.2f ms, p99 %.2f, máx %.2f | "
        "%.0f fps presentados\n",
        work.size(), gpu_context_.width(), gpu_context_.height(), work[work.size() / 2],
        work[work.size() * 99 / 100], work.back(), static_cast<double>(work.size()) / seconds);
    std::fflush(stdout);
}

void Application::print_stats(const std::string& label) {
    std::ifstream status("/proc/self/status");
    long rss_kib = 0;
    for (std::string line; std::getline(status, line);) {
        if (line.starts_with("VmRSS:")) {
            rss_kib = std::atol(line.c_str() + 6);
        }
    }
    if (!animation_frames_ms_.empty()) {
        std::ranges::sort(animation_frames_ms_);
        const size_t count = animation_frames_ms_.size();
        std::printf(
            "animación %s: %zu fotogramas | intervalo mediana %.2f ms, p99 %.2f, "
            "máx %.2f\n",
            label.c_str(), count, static_cast<double>(animation_frames_ms_[count / 2]),
            static_cast<double>(animation_frames_ms_[count * 99 / 100]),
            static_cast<double>(animation_frames_ms_.back()));
        animation_frames_ms_.clear();
    }
    const auto& layout = active_tab().paragraph_builder;
    std::printf("bloques %s: %zu construidos de %zu\n", label.c_str(), layout.ready_blocks(),
                layout.blocks().size());
    std::printf(
        "stats %s: GPU \"%s\" | ventana %dx%d | RSS %.1f MiB | caché GPU %.1f MiB | "
        "imágenes %.2f MiB | pestañas %zu\n",
        label.c_str(), gpu_context_.device_name().c_str(), gpu_context_.width(),
        gpu_context_.height(), static_cast<double>(rss_kib) / 1024.0,
        static_cast<double>(gpu_context_.resource_cache_bytes()) / 1048576.0,
        static_cast<double>(render::ImageStore::instance().cached_bytes()) / 1048576.0,
        tabs_.size());
    std::fflush(stdout);
}

void Application::save_screenshot(SkSurface* surface, const std::string& path) {
    // Repaint on a GPU surface of our own to be able to read the pixels.
    sk_sp<SkSurface> offscreen = surface->makeSurface(gpu_context_.width(), gpu_context_.height());
    if (!offscreen) {
        std::fprintf(stderr, "vellum: no se pudo crear la superficie de captura\n");
        return;
    }
    draw_frame(offscreen->getCanvas());
    SkBitmap bitmap;
    bitmap.allocPixels(offscreen->imageInfo().makeColorType(kRGBA_8888_SkColorType));
    SkPixmap pixels;
    SkFILEWStream file(path.c_str());
    if (!offscreen->readPixels(bitmap, 0, 0) || !bitmap.peekPixels(&pixels) ||
        !SkPngEncoder::Encode(&file, pixels, {})) {
        std::fprintf(stderr, "vellum: falló la captura %s\n", path.c_str());
    }
}

}  // namespace vellum::app
