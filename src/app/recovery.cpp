// SPDX-License-Identifier: MIT
#include "app/recovery.h"

#include <algorithm>
#include <chrono>
#include <filesystem>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

#include "app/file_io.h"
#include "platform/paths.h"

namespace vellum::app {

namespace fs = std::filesystem;

namespace {

constexpr std::string_view kHeader = "vellum-recovery 1\n";

// true if no live process holds that lock.
bool is_free(const std::string& lock_path) {
#ifndef _WIN32
    const int fd = ::open(lock_path.c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        return true;
    }
    const bool taken = ::flock(fd, LOCK_EX | LOCK_NB) != 0;
    ::close(fd);
    return !taken;
#else
    // The lock is a file opened without sharing: while its owner lives, nobody else
    // can open it.
    const HANDLE file = CreateFileW(fs::path(lock_path).c_str(), GENERIC_WRITE, 0, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return GetLastError() == ERROR_FILE_NOT_FOUND;
    }
    CloseHandle(file);
    return true;
#endif
}

}  // namespace

Recovery::Recovery(std::string directory) : directory_(std::move(directory)) {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    session_ = std::to_string(std::chrono::duration_cast<std::chrono::microseconds>(now).count());
    std::error_code error;
    fs::create_directories(directory_, error);
    fs::permissions(directory_, fs::perms::owner_all, error);
    session_ += "." + std::to_string(platform::process_id());
#ifndef _WIN32
    const std::string path = directory_ + "/" + session_ + ".lock";
    lock_ = ::open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0600);
    if (lock_ >= 0) {
        (void)::flock(lock_, LOCK_EX | LOCK_NB);
    }
#else
    const HANDLE file =
        CreateFileW(fs::path(directory_ + "/" + session_ + ".lock").c_str(), GENERIC_WRITE, 0,
                    nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        lock_ = file;
    }
#endif
}

Recovery::~Recovery() {
#ifndef _WIN32
    if (lock_ >= 0) {
        ::close(lock_);
    }
#else
    if (lock_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(lock_));
    }
#endif
}

std::string Recovery::file_of(uint64_t id) const {
    return directory_ + "/" + session_ + "-" + std::to_string(id) + ".rec";
}

bool Recovery::store(uint64_t id, const std::string& document_path, std::string_view content) {
    std::string data(kHeader);
    data += document_path + "\n";
    data += content;
    if (!write_atomic(file_of(id), data, true).empty()) {
        return false;
    }
    if (std::ranges::find(stored_, id) == stored_.end()) {
        stored_.push_back(id);
    }
    return true;
}

void Recovery::remove(uint64_t id) {
    if (std::erase(stored_, id) > 0) {
        std::error_code error;
        fs::remove(file_of(id), error);
    }
}

void Recovery::clear() {
    while (!stored_.empty()) {
        remove(stored_.back());
    }
#ifdef _WIN32
    // An open file cannot be deleted: let the lock go first.
    if (lock_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(lock_));
        lock_ = nullptr;
    }
#endif
    std::error_code error;
    fs::remove(directory_ + "/" + session_ + ".lock", error);
}

std::vector<Recovery::Snapshot> Recovery::orphans() const {
    std::vector<Snapshot> found;
    std::vector<fs::path> locks;
    std::error_code error;
    for (const auto& entry : fs::directory_iterator(directory_, error)) {
        const std::string name = entry.path().filename().string();
        if (entry.path().extension() == ".lock") {
            locks.push_back(entry.path());
            continue;
        }
        const size_t dash = name.rfind('-');
        if (entry.path().extension() != ".rec" || dash == std::string::npos) {
            continue;
        }
        const std::string session = name.substr(0, dash);
        if (session == session_ || !is_free(directory_ + "/" + session + ".lock")) {
            continue;
        }
        std::string reason;
        const std::optional<std::string> data = read_text(entry.path().string(), reason);
        if (!data || !data->starts_with(kHeader)) {
            continue;
        }
        const size_t end = data->find('\n', kHeader.size());
        if (end == std::string::npos) {
            continue;
        }
        found.push_back({entry.path().string(), data->substr(kHeader.size(), end - kHeader.size()),
                         data->substr(end + 1)});
    }
    // Locks of dead sessions that no longer protect anything.
    for (const fs::path& lock : locks) {
        const std::string prefix = lock.stem().string() + "-";
        const bool used = std::ranges::any_of(found, [&](const Snapshot& s) {
            return fs::path(s.file).filename().string().starts_with(prefix);
        });
        if (!used && lock.stem().string() != session_ && is_free(lock.string())) {
            fs::remove(lock, error);
        }
    }
    std::ranges::sort(found, {}, &Snapshot::file);
    return found;
}

void Recovery::discard(const Snapshot& snapshot) {
    std::error_code error;
    fs::remove(snapshot.file, error);
}

}  // namespace vellum::app
