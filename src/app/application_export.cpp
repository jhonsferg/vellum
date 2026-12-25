// SPDX-License-Identifier: MIT
// Export to PDF and HTML, and printing through the PDF.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>

#include "app/application.h"
#include "app/export.h"
#include "app/file_io.h"
#include "app/links.h"
#include "i18n/i18n.h"
#include "platform/paths.h"
#include "render/image_store.h"

namespace vellum::app {

namespace {

namespace fs = std::filesystem;

std::string document_name(const DocumentTab& tab) {
    return tab.file_path.empty() ? std::string("documento")
                                 : fs::path(tab.file_path).stem().string();
}

}  // namespace

namespace {

// Runs `vellum --export` and waits. It is a separate process because the PDF
// uses the same Skia, Graphviz and formula caches as the window.
bool run_export(const std::vector<std::string>& arguments) {
    std::vector<const char*> argv;
    for (const std::string& argument : arguments) {
        argv.push_back(argument.c_str());
    }
    argv.push_back(nullptr);
    const std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(
        SDL_CreateProcess(argv.data(), false), SDL_DestroyProcess);
    if (process == nullptr) {
        return false;
    }
    int code = -1;
    const bool finished = SDL_WaitProcess(process.get(), true, &code);
    return finished && code == 0;
}

}  // namespace

// What the tab shows is exported, saved or not.
void Application::export_active(const std::string& path, bool open_after) {
    DocumentTab& tab = active_tab();
    const std::string base_dir = tab.file_path.empty()
                                     ? fs::current_path().string()
                                     : fs::path(tab.file_path).parent_path().string();
    const auto finished = [this, path, open_after](const std::string& error) {
        if (!error.empty()) {
            std::fprintf(stderr, "vellum: no se pudo exportar %s: %s\n", path.c_str(),
                         error.c_str());
            ask(tr("No se pudo exportar"), tr("No se pudo exportar ") + path + ": " + tr(error),
                {{0, tr("Aceptar")}}, 0);
        } else if (open_after) {
            notify(tr("Abriendo el PDF para imprimirlo"));
            open_external(file_url(path));
        } else {
            notify(tr("Exportado a ") + path);
        }
        needs_redraw_ = true;
    };
    std::string extension = fs::path(path).extension().string();
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const bool remote = render::ImageStore::instance().remote_enabled();
    // HTML is quick; PDF takes seconds.
    if (extension != ".pdf") {
        finished(
            export_document(tab.text_buffer.content(), base_dir, document_name(tab), path, remote));
        return;
    }
    // A copy of the text as it is, under the name that will be the title.
    std::error_code error;
    const fs::path folder = fs::path(config_dir_) / "export" / std::to_string(++export_count_);
    fs::create_directories(folder, error);
    fs::permissions(folder, fs::perms::owner_all, error);
    const fs::path source = folder / (document_name(tab) + ".md");
    const std::string failed = write_atomic(source.string(), tab.text_buffer.content(), false);
    if (!failed.empty()) {
        finished(failed);
        return;
    }
    const char* base = SDL_GetBasePath();
    std::vector<std::string> arguments{(fs::path(base != nullptr ? base : "") / "vellum").string(),
                                       "--export",
                                       path,
                                       source.string(),
                                       "--base-dir",
                                       base_dir};
    if (!remote) {
        arguments.emplace_back("--no-remote-images");
    }
    notify(tr("Exportando…"));
    exporter_->post([finished, arguments = std::move(arguments), folder]() -> Worker::Done {
        const bool done = run_export(arguments);
        std::error_code ignored;
        fs::remove_all(folder, ignored);
        return [finished, done] {
            finished(done ? std::string() : std::string("no se pudo generar el documento"));
        };
    });
}

// `extension` is "pdf" or "html".
void Application::export_as(const std::string& extension) {
    std::string path;
#ifdef VELLUM_ENABLE_SCRIPTING
    path = std::exchange(scripted_path_, {});
#endif
    if (path.empty()) {
        path = choose_file(ui::FileDialog::Mode::Save, tr("Exportar"),
                           document_name(active_tab()) + "." + extension, {"." + extension});
    }
    if (path.empty()) {
        return;
    }
    if (fs::path(path).extension().empty()) {
        path += "." + extension;
    }
    export_active(path, false);
}

// The system PDF viewer provides the print dialog.
void Application::print_document() {
    std::error_code error;
    const fs::path dir = platform::cache_folder() / "print";
    fs::create_directories(dir, error);
    // It may contain the document text: for its owner only.
    fs::permissions(dir, fs::perms::owner_all, error);
    const std::string path = (dir / (document_name(active_tab()) + ".pdf")).string();
    export_active(path, true);
}

}  // namespace vellum::app
