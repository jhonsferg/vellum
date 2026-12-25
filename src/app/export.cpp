// SPDX-License-Identifier: MIT
#include "app/export.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <optional>

#include "app/file_io.h"
#include "editor/preprocess.h"
#include "render/export/html.h"
#include "render/export/pdf.h"
#include "render/image_store.h"
#include "vellum/mdcore.hpp"

namespace vellum::app {

std::string export_document(std::string_view text, const std::string& base_dir,
                            const std::string& title, const std::string& path, bool remote_images) {
    std::string extension = std::filesystem::path(path).extension().string();
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const std::string source = editor::preprocess(text);
    std::optional<std::string> bytes;
    if (extension == ".pdf") {
        render::ImageStore::instance().set_remote_enabled(remote_images);
        const auto document = vellum::mdcore::Document::parse(source);
        if (document) {
            bytes = render::export_pdf(*document, base_dir, title);
        }
    } else if (extension == ".html" || extension == ".htm") {
        bytes = render::export_html(source, base_dir, title, remote_images);
    } else {
        return "la extensión debe ser .pdf o .html";
    }
    return bytes ? write_atomic(path, *bytes) : "no se pudo generar el documento";
}

}  // namespace vellum::app
