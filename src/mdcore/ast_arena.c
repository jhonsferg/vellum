// SPDX-License-Identifier: MIT
#include <stdalign.h>
#include <stdlib.h>

#include "internal/arena.h"

#define VMD_ARENA_MIN_BLOCK_SIZE ((size_t)4096)

typedef struct VmdArenaBlock {
    // Aligning the first member aligns the header, and so the data after it.
    alignas(max_align_t) struct VmdArenaBlock* next;  // previous (older) block, or NULL
    size_t capacity;
    size_t used;
    // The data bytes of the block follow this header, see vmd_arena_block_data().
} VmdArenaBlock;

struct VmdArena {
    VmdArenaBlock* current;  // newest block (where allocations happen)
    size_t default_block_size;
};

static unsigned char* vmd_arena_block_data(VmdArenaBlock* block) {
    return (unsigned char*)block + sizeof(VmdArenaBlock);
}

static size_t vmd_align_up(size_t value, size_t alignment) {
    return (value + (alignment - 1)) & ~(alignment - 1);
}

static VmdArenaBlock* vmd_arena_block_create(size_t capacity) {
    VmdArenaBlock* block = (VmdArenaBlock*)malloc(sizeof(VmdArenaBlock) + capacity);
    if (block == NULL) {
        return NULL;
    }
    block->next = NULL;
    block->capacity = capacity;
    block->used = 0;
    return block;
}

VmdArena* vmd_arena_create(size_t initial_capacity) {
    VmdArena* arena = (VmdArena*)malloc(sizeof(VmdArena));
    if (arena == NULL) {
        return NULL;
    }

    const size_t block_size =
        initial_capacity > VMD_ARENA_MIN_BLOCK_SIZE ? initial_capacity : VMD_ARENA_MIN_BLOCK_SIZE;

    VmdArenaBlock* first = vmd_arena_block_create(block_size);
    if (first == NULL) {
        free(arena);
        return NULL;
    }

    arena->current = first;
    arena->default_block_size = block_size;
    return arena;
}

void* vmd_arena_alloc(VmdArena* arena, size_t size) {
    if (arena == NULL || size == 0) {
        return NULL;
    }

    const size_t aligned_size = vmd_align_up(size, alignof(max_align_t));

    VmdArenaBlock* block = arena->current;
    if (block->used + aligned_size > block->capacity) {
        // It does not fit in the current block: allocate a new one, large enough for
        // this request even if it exceeds the default block size.
        const size_t new_capacity =
            aligned_size > arena->default_block_size ? aligned_size : arena->default_block_size;
        VmdArenaBlock* new_block = vmd_arena_block_create(new_capacity);
        if (new_block == NULL) {
            return NULL;
        }
        new_block->next = arena->current;
        arena->current = new_block;
        block = new_block;
    }

    void* ptr = vmd_arena_block_data(block) + block->used;
    block->used += aligned_size;
    return ptr;
}

void vmd_arena_destroy(VmdArena* arena) {
    if (arena == NULL) {
        return;
    }

    VmdArenaBlock* block = arena->current;
    while (block != NULL) {
        VmdArenaBlock* next = block->next;
        free(block);
        block = next;
    }

    free(arena);
}
