// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Recovery copies of unsaved work. */

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace vellum::app {

/// @brief Copies of unsaved work, for after an unexpected exit.
///
/// Each process holds a lock while it lives: the copies under a free lock are
/// orphans.
class Recovery {
   public:
    /// @brief A recovered unsaved document.
    struct Snapshot {
        std::string file;           ///< the copy
        std::string document_path;  ///< empty: untitled document
        std::string content;        ///< Text that had not been saved.
    };

    /// @brief Takes the lock of this process inside `directory`.
    explicit Recovery(std::string directory);
    ~Recovery();  // releases the lock; the copies stay
    Recovery(const Recovery&) = delete;
    Recovery& operator=(const Recovery&) = delete;

    /// @brief Writes or replaces the copy of a tab; false on failure.
    bool store(uint64_t id, const std::string& document_path, std::string_view content);
    void remove(uint64_t id);  ///< Removes the copy of a tab.
    /// @brief Normal exit: nothing of its own remains.
    void clear();
    /// @brief Copies left by processes that no longer exist.
    [[nodiscard]] std::vector<Snapshot> orphans() const;
    static void discard(const Snapshot& snapshot);  ///< Deletes an orphan copy.

   private:
    [[nodiscard]] std::string file_of(uint64_t id) const;

    std::string directory_;
    std::string session_;
    std::vector<uint64_t> stored_;
#ifdef _WIN32
    void* lock_ = nullptr;  // HANDLE
#else
    int lock_ = -1;
#endif
};

}  // namespace vellum::app
