// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Public types of mdcore. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Non-owning view of a string.
 *
 * `data` is not necessarily NUL-terminated: always use it with `length`. Valid
 * only while the VmdDocument it came from is alive.
 */
typedef struct VmdStringView {
    const char* data;  ///< First byte of the string; not NUL-terminated.
    size_t length;     ///< Length in bytes.
} VmdStringView;

/**
 * @brief Node types of the syntax tree of a Markdown document.
 *
 * They follow the blocks and spans md4c reports through its SAX callbacks
 * (CommonMark plus the relevant GFM extensions). The set grows as parser.c
 * handles more of them.
 */
typedef enum VmdNodeType {
    VMD_NODE_DOCUMENT = 0,
    VMD_NODE_HEADING,
    VMD_NODE_PARAGRAPH,
    VMD_NODE_CODE_BLOCK,
    VMD_NODE_LIST,
    VMD_NODE_LIST_ITEM,
    VMD_NODE_TABLE,
    VMD_NODE_TABLE_ROW,
    VMD_NODE_TABLE_CELL,
    VMD_NODE_BLOCKQUOTE,
    VMD_NODE_THEMATIC_BREAK,
    VMD_NODE_TEXT,
    VMD_NODE_EMPHASIS,
    VMD_NODE_STRONG,
    VMD_NODE_STRIKETHROUGH,
    VMD_NODE_CODE_SPAN,
    VMD_NODE_LINK,
    VMD_NODE_IMAGE,
    VMD_NODE_HTML_BLOCK,  /* raw block-level HTML (TEXT children) */
    VMD_NODE_HTML_INLINE, /* inline HTML tag (text in the node itself) */
    VMD_NODE_MATH,        /* LaTeX formula (TEXT children) */
} VmdNodeType;

/* Bits returned by vmd_node_flags(). */
#define VMD_FLAG_ORDERED 0x1u      /**< ordered LIST (even if it starts at 0) */
#define VMD_FLAG_TASK 0x2u         /**< LIST_ITEM with a [ ] / [x] box */
#define VMD_FLAG_TASK_CHECKED 0x4u /**< LIST_ITEM with a ticked box */
#define VMD_FLAG_DISPLAY 0x8u      /**< display MATH ("$$") */

#ifdef __cplusplus
}  // extern "C"
#endif
