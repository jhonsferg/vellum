// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Files written by vellum before the TOML configuration. */

#include <filesystem>

#include "app/storage.h"

namespace vellum::app {

/// @brief Converts what an earlier version left in `old_folder` into the files of
/// `storage`. It never overwrites, and keeps the old settings, session and recent
/// files with ".old" added to their names.
void migrate_legacy(const std::filesystem::path& old_folder, const Storage& storage);

}  // namespace vellum::app
