// SPDX-License-Identifier: MIT
#include "internal/ast.h"

#include <stddef.h>

#include "vellum/mdcore/node.h"

VmdNode* vmd_ast_new_node(VmdArena* arena, VmdNodeType type) {
    VmdNode* node = (VmdNode*)vmd_arena_alloc(arena, sizeof(VmdNode));
    if (node == NULL) {
        return NULL;
    }
    node->type = type;
    node->text.data = NULL;
    node->text.length = 0;
    node->detail = 0;
    node->flags = 0;
    node->first_child = NULL;
    node->last_child = NULL;
    node->next_sibling = NULL;
    return node;
}

void vmd_ast_set_text(VmdNode* node, VmdStringView text) {
    if (node == NULL) {
        return;
    }
    node->text = text;
}

void vmd_ast_set_detail(VmdNode* node, unsigned detail) {
    if (node == NULL) {
        return;
    }
    node->detail = detail;
}

void vmd_ast_append_child(VmdNode* parent, VmdNode* child) {
    if (parent == NULL || child == NULL) {
        return;
    }

    if (parent->first_child == NULL) {
        parent->first_child = child;
    } else {
        parent->last_child->next_sibling = child;
    }
    parent->last_child = child;
}

// Implementation of the public API declared in include/vellum/mdcore/node.h.
// It lives here because this file knows the layout of `struct VmdNode`.

VmdNodeType vmd_node_type(const VmdNode* node) { return node->type; }

const VmdNode* vmd_node_first_child(const VmdNode* node) { return node->first_child; }

const VmdNode* vmd_node_next_sibling(const VmdNode* node) { return node->next_sibling; }

VmdStringView vmd_node_text(const VmdNode* node) { return node->text; }

unsigned vmd_node_detail(const VmdNode* node) { return node->detail; }

unsigned vmd_node_flags(const VmdNode* node) { return node->flags; }
