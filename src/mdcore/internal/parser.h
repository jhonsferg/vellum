// SPDX-License-Identifier: MIT
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "arena.h"
#include "vellum/mdcore/node.h"

/**
 * @file
 * @brief Markdown parser of mdcore. Internal, not part of the public API.
 */

/**
 * @brief Parses a text with md4c and fills `root` with the resulting tree.
 *
 * Uses MD_DIALECT_GITHUB (tables, strikethrough, task lists, permissive
 * autolinks) plus LaTeX math. Every node and every copied text is allocated in
 * `arena`.
 *
 * @param arena Arena that will own the tree.
 * @param root Existing document node.
 * @param text Input; it does not need a terminating NUL.
 * @param length Length of `text` in bytes.
 * @return false if md_parse() aborts or an allocation fails. The tree may then
 *         be incomplete: the caller must destroy the whole arena.
 */
bool vmd_parser_run(VmdArena* arena, VmdNode* root, const char* text, size_t length);
