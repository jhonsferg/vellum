// SPDX-License-Identifier: MIT
#include <SDL3/SDL.h>

#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/application.h"
#include "app/export.h"
#include "app/file_io.h"

namespace {

// "--export out.pdf in.md": converts without opening a window.
int export_and_exit(const std::string& input, const std::string& output, bool remote_images,
                    const std::string& base_dir) {
    std::string error;
    const std::optional<std::string> text = vellum::app::read_text(input, error);
    if (text) {
        const std::filesystem::path path = std::filesystem::absolute(input);
        error = vellum::app::export_document(
            *text, base_dir.empty() ? path.parent_path().string() : base_dir, path.stem().string(),
            output, remote_images);
    }
    if (!error.empty()) {
        std::fprintf(stderr, "vellum: %s\n", error.c_str());
        return 1;
    }
    return 0;
}

// Started from the desktop there is no terminal to read: say it in a window too.
// Scripted runs have nobody to close it.
void report_fatal_error(const char* message) {
    std::fprintf(stderr, "vellum: error fatal: %s\n", message);
    if (std::getenv("VELLUM_SCRIPT") == nullptr) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "vellum", message, nullptr);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--export") {
        bool remote = true;
        std::string base_dir;  // where the relative paths of the document start
        for (int i = 4; i < argc; ++i) {
            if (std::string_view(argv[i]) == "--no-remote-images") {
                remote = false;
            } else if (std::string_view(argv[i]) == "--base-dir" && i + 1 < argc) {
                base_dir = argv[++i];
            }
        }
        if (argc < 4) {
            std::fprintf(stderr, "uso: vellum --export salida.{pdf,html} entrada.md\n");
            return 2;
        }
        return export_and_exit(argv[3], argv[2], remote, base_dir);
    }
    // The keyboard (dead keys, input methods) needs the system encoding. Numbers
    // are still read with a decimal point.
    std::setlocale(LC_CTYPE, "");
    // With this identifier the desktop associates the window with its .desktop file.
    SDL_SetAppMetadata("vellum", nullptr, "vellum");

    try {
        std::vector<std::string> paths;
        bool remote_images = true;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--no-remote-images") {
                remote_images = false;
            } else {
                paths.push_back(argument);
            }
        }
        // Declared before the application, so it shuts SDL down after it.
        // Without SDL_Quit() the D-Bus connection and other state stay open.
        const struct SdlSession {
            ~SdlSession() { SDL_Quit(); }
        } session;
        vellum::app::Application app(paths, remote_images);
        return app.run();
    } catch (const std::exception& e) {
        report_fatal_error(e.what());
        return 1;
    }
}
