// SPDX-License-Identifier: MIT
#include "app/file_io.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace vellum::app {

namespace fs = std::filesystem;

FileStamp stamp_of(const std::string& path) {
    std::error_code error;
    FileStamp stamp;
    if (!fs::is_regular_file(path, error)) {
        return stamp;
    }
    stamp.modified = fs::last_write_time(path, error);
    stamp.size = fs::file_size(path, error);
    stamp.exists = !error;
    return stamp;
}

std::optional<std::string> read_text(const std::string& path, std::string& error) {
    std::error_code code;
    if (fs::is_directory(path, code)) {
        error = "es una carpeta";
        return std::nullopt;
    }
    if (!fs::is_regular_file(path, code)) {
        error = fs::exists(path, code) ? "no es un fichero normal" : "no existe";
        return std::nullopt;
    }
    if (fs::file_size(path, code) > kMaxDocumentBytes) {
        error = "es demasiado grande";
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "no se puede leer";
        return std::nullopt;
    }
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (file.bad()) {
        error = "falló la lectura";
        return std::nullopt;
    }
    if (content.find('\0') != std::string::npos) {
        error = "no es un fichero de texto";
        return std::nullopt;
    }
    return content;
}

#ifndef _WIN32

namespace {

// Real target of a symbolic link (even if it points to something missing).
fs::path resolve(fs::path path) {
    std::error_code error;
    for (int depth = 0; depth < 16 && fs::is_symlink(path, error); ++depth) {
        const fs::path target = fs::read_symlink(path, error);
        if (error) {
            break;
        }
        path = target.is_absolute() ? target : path.parent_path() / target;
    }
    return path;
}

std::string failure(const char* what) { return std::string(what) + ": " + std::strerror(errno); }

}  // namespace

std::string write_atomic(const std::string& path, std::string_view data, bool private_file) {
    const fs::path target = resolve(path);
    struct stat previous{};
    const bool existed = ::stat(target.c_str(), &previous) == 0;
    if (existed && !S_ISREG(previous.st_mode)) {
        return "el destino no es un fichero normal";
    }
    // rename() would ignore the write permission of the file.
    if (existed && ::access(target.c_str(), W_OK) != 0) {
        return failure("sin permiso de escritura");
    }

    const fs::path folder = target.has_parent_path() ? target.parent_path() : fs::path(".");
    std::string pattern = (folder / ".vellum-XXXXXX").string();
    std::vector<char> name(pattern.begin(), pattern.end());
    name.push_back('\0');
    const int fd = ::mkstemp(name.data());
    if (fd < 0) {
        return failure("no se pudo crear el fichero temporal");
    }
    std::string error;
    for (size_t done = 0; done < data.size() && error.empty();) {
        const ssize_t written = ::write(fd, data.data() + done, data.size() - done);
        if (written > 0) {
            done += static_cast<size_t>(written);
        } else if (written < 0 && errno != EINTR) {
            error = failure("no se pudo escribir");
        }
    }
    if (error.empty() && !private_file) {
        mode_t mode = previous.st_mode & 07777;
        if (!existed) {
            const mode_t mask = ::umask(0);
            ::umask(mask);
            mode = 0666 & ~mask;
        } else if (::fchown(fd, static_cast<uid_t>(-1), previous.st_gid) != 0) {
            // No permission to keep the group: continue with our own.
        }
        if (::fchmod(fd, mode) != 0) {
            error = failure("no se pudieron conservar los permisos");
        }
    }
    if (error.empty() && ::fsync(fd) != 0) {
        error = failure("no se pudo volcar a disco");
    }
    if (::close(fd) != 0 && error.empty()) {
        error = failure("no se pudo cerrar");
    }
    if (error.empty() && ::rename(name.data(), target.c_str()) != 0) {
        error = failure("no se pudo sustituir el fichero");
    }
    if (!error.empty()) {
        ::unlink(name.data());
        return error;
    }
    if (const int dir = ::open(folder.c_str(), O_RDONLY | O_DIRECTORY); dir >= 0) {
        (void)::fsync(dir);
        ::close(dir);
    }
    return {};
}

#else

std::string write_atomic(const std::string& path, std::string_view data, bool /*private_file*/) {
    const fs::path target(path);
    const DWORD previous = GetFileAttributesW(target.c_str());
    const bool existed = previous != INVALID_FILE_ATTRIBUTES;
    if (existed && (previous & FILE_ATTRIBUTE_DIRECTORY) != 0) {
        return "el destino no es un fichero normal";
    }
    if (existed && (previous & FILE_ATTRIBUTE_READONLY) != 0) {
        return "sin permiso de escritura";
    }

    const fs::path temporary(path + ".vellum-tmp");
    const HANDLE file = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                    FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return "no se pudo crear el fichero temporal";
    }
    bool written = true;
    for (size_t done = 0; written && done < data.size();) {
        const auto chunk = static_cast<DWORD>(std::min<size_t>(data.size() - done, 1U << 30U));
        DWORD count = 0;
        written = WriteFile(file, data.data() + done, chunk, &count, nullptr) != 0 && count > 0;
        done += count;
    }
    written = written && FlushFileBuffers(file) != 0;
    written = CloseHandle(file) != 0 && written;
    if (!written) {
        DeleteFileW(temporary.c_str());
        return "no se pudo escribir";
    }
    // ReplaceFile keeps the attributes, permissions and creation date of the file it
    // replaces; a plain move covers new files and file systems without it.
    if (existed && ReplaceFileW(target.c_str(), temporary.c_str(), nullptr,
                                REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr) != 0) {
        return {};
    }
    if (MoveFileExW(temporary.c_str(), target.c_str(),
                    MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) == 0) {
        DeleteFileW(temporary.c_str());
        return "no se pudo sustituir el fichero";
    }
    return {};
}

#endif

}  // namespace vellum::app
