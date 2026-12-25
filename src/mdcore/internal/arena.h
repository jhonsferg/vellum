// SPDX-License-Identifier: MIT
#pragma once

#include <stddef.h>

/**
 * @file
 * @brief Arena allocator of mdcore. Internal: only the sources in src/mdcore/
 * include it.
 */

/**
 * @brief Arena allocator made of chained blocks.
 *
 * Every node and string of a VmdDocument is allocated here; destroying the
 * arena releases all of them at once.
 */
typedef struct VmdArena VmdArena;

/**
 * @brief Creates an arena.
 * @param initial_capacity Minimum size of the first block, in bytes.
 * @return The arena, or NULL if memory runs out.
 */
VmdArena* vmd_arena_create(size_t initial_capacity);

/**
 * @brief Reserves memory aligned to max_align_t inside the arena.
 *
 * A new block is chained when the current one has no room.
 *
 * @return NULL if `size` is 0 or malloc() fails.
 */
void* vmd_arena_alloc(VmdArena* arena, size_t size);

/** @brief Releases every block and the arena itself. NULL is ignored. */
void vmd_arena_destroy(VmdArena* arena);
