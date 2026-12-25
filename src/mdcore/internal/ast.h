// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Layout and construction of syntax tree nodes. Internal to mdcore. */

#include "arena.h"
#include "vellum/mdcore/node.h"
#include "vellum/mdcore/types.h"

// Layout behind the opaque VmdNode type declared in
// include/vellum/mdcore/node.h. Visible only inside src/mdcore/.
/// @brief Node of the syntax tree.
struct VmdNode {
    VmdNodeType type;      ///< Kind of node.
    VmdStringView text;    ///< empty (data=NULL, length=0) if it does not apply
    unsigned detail;       ///< see vmd_node_detail(); 0 if it does not apply
    unsigned flags;        ///< VMD_FLAG_* bits
    VmdNode* first_child;  ///< First child, or NULL.
    /// @brief Last child, kept to append in O(1).
    VmdNode* last_child;    // to append children in O(1)
    VmdNode* next_sibling;  ///< Next sibling, or NULL.
};

/**
 * @brief Creates a node inside `arena`, with no children, siblings or text.
 * @return NULL only if the arena cannot satisfy the allocation.
 */
VmdNode* vmd_ast_new_node(VmdArena* arena, VmdNodeType type);

/** @brief Sets the text view of `node`. `text.data` is not copied. */
void vmd_ast_set_text(VmdNode* node, VmdStringView text);

/** @brief Sets the numeric attribute. @see vmd_node_detail() */
void vmd_ast_set_detail(VmdNode* node, unsigned detail);

/**
 * @brief Appends `child` as the last child of `parent`, in constant time.
 */
void vmd_ast_append_child(VmdNode* parent, VmdNode* child);
