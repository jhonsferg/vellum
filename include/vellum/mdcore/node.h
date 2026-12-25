// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Read access to the nodes of the syntax tree. */

#include <stddef.h>

#include "vellum/mdcore/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Opaque node of the syntax tree.
 *
 * Its memory belongs to the arena of the VmdDocument that contains it: it is
 * never released on its own, and no VmdNode pointer is valid after
 * vmd_document_free() has been called on the owning document.
 */
typedef struct VmdNode VmdNode;

/** @brief Type of this node. */
VmdNodeType vmd_node_type(const VmdNode* node);

/**
 * @brief First child of this node.
 * @return NULL if it has no children (a VMD_NODE_TEXT is always a leaf).
 */
const VmdNode* vmd_node_first_child(const VmdNode* node);

/**
 * @brief Next sibling in the list of children of the parent.
 * @return NULL if this is the last one.
 */
const VmdNode* vmd_node_next_sibling(const VmdNode* node);

/**
 * @brief Text attached to this node, such as the content of a VMD_NODE_TEXT.
 *
 * Empty for purely structural nodes. The view points into the arena of the
 * document; see the ownership note in VmdStringView.
 */
VmdStringView vmd_node_text(const VmdNode* node);

/**
 * @brief Generic numeric attribute; its meaning depends on vmd_node_type().
 *
 * - VMD_NODE_HEADING: heading level (1-6).
 * - VMD_NODE_TABLE_CELL: column alignment (0=default, 1=left, 2=center,
 *   3=right, the same values as MD_ALIGN in md4c).
 * - VMD_NODE_LIST: 0 for an unordered list, or the start number of an ordered
 *   one (1 for a list that starts at 1).
 * - Any other type: always 0.
 */
unsigned vmd_node_detail(const VmdNode* node);

/** @brief VMD_FLAG_* bits (see types.h); 0 if none applies. */
unsigned vmd_node_flags(const VmdNode* node);

/**
 * @brief Copies a text decoding its HTML entities.
 *
 * @param text Input bytes.
 * @param length Number of bytes to read.
 * @param[out] out Destination; it must hold at least 2 * length bytes.
 * @return Number of bytes written.
 */
size_t vmd_decode_entities(const char* text, size_t length, char* out);

#ifdef __cplusplus
}  // extern "C"
#endif
