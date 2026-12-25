// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Parsing a Markdown text and owning the result. */

#include "vellum/mdcore/node.h"
#include "vellum/mdcore/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief A parsed Markdown document.
 *
 * Owns the arena that holds all its VmdNode objects and every string their
 * VmdStringView values point to.
 */
typedef struct VmdDocument VmdDocument;

/**
 * @brief Parses a Markdown text into a new document.
 *
 * @param text Input; it does not need a terminating NUL.
 * @param length Length of `text` in bytes.
 * @return The document, or NULL if parsing fails (for instance when memory runs
 *         out). The caller owns it and releases it with vmd_document_free().
 */
VmdDocument* vmd_parse(const char* text, size_t length);

/**
 * @brief Releases a document and everything it owns (arena, nodes, text views).
 *
 * This is the only correct way to release a VmdDocument.
 *
 * @param doc Document to release; NULL is ignored.
 */
void vmd_document_free(VmdDocument* doc);

/** @brief Root of the syntax tree (always VMD_NODE_DOCUMENT), or NULL. */
const VmdNode* vmd_document_root(const VmdDocument* doc);

#ifdef __cplusplus
}  // extern "C"
#endif
