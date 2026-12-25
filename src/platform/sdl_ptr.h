// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Owning pointers for memory allocated by SDL. */

#include <SDL3/SDL_stdinc.h>

#include <memory>

namespace vellum::platform {

/// Releases memory that SDL allocated and handed to the caller.
struct SdlFree {
    /// @brief Frees the memory with SDL_free().
    void operator()(void* memory) const noexcept { SDL_free(memory); }
};

/// Owning pointer for memory that must be released with SDL_free().
template <typename T>
using SdlPtr = std::unique_ptr<T, SdlFree>;

}  // namespace vellum::platform
