// SPDX-License-Identifier: MIT
#include "vellum/mdcore/document.h"

#include <stdlib.h>

#include "internal/arena.h"
#include "internal/ast.h"
#include "internal/parser.h"

#define VMD_DOCUMENT_ARENA_INITIAL_CAPACITY ((size_t)8192)

struct VmdDocument {
    VmdArena* arena;
    VmdNode* root;
};

VmdDocument* vmd_parse(const char* text, size_t length) {
    (void)text;
    (void)length;

    VmdArena* arena = vmd_arena_create(VMD_DOCUMENT_ARENA_INITIAL_CAPACITY);
    if (arena == NULL) {
        return NULL;
    }

    VmdNode* root = vmd_ast_new_node(arena, VMD_NODE_DOCUMENT);
    if (root == NULL) {
        vmd_arena_destroy(arena);
        return NULL;
    }

    if (!vmd_parser_run(arena, root, text, length)) {
        vmd_arena_destroy(arena);
        return NULL;
    }

    VmdDocument* doc = (VmdDocument*)malloc(sizeof(VmdDocument));
    if (doc == NULL) {
        vmd_arena_destroy(arena);
        return NULL;
    }

    doc->arena = arena;
    doc->root = root;
    return doc;
}

void vmd_document_free(VmdDocument* doc) {
    if (doc == NULL) {
        return;
    }
    vmd_arena_destroy(doc->arena);  // releases the arena and, with it, doc->root
    free(doc);
}

const VmdNode* vmd_document_root(const VmdDocument* doc) {
    if (doc == NULL) {
        return NULL;
    }
    return doc->root;
}
