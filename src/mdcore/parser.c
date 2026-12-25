// SPDX-License-Identifier: MIT
#include "internal/parser.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "entity.h"
#include "internal/arena.h"
#include "internal/ast.h"
#include "md4c.h"
#include "vellum/mdcore/node.h"
#include "vellum/mdcore/types.h"

// Connects the SAX callbacks of md4c to the syntax tree of mdcore (see
// internal/ast.h). A single MD_PARSER drives the whole session; the mutable
// state (arena, stack of open nodes, allocation failure flag) travels in
// `userdata`.

typedef struct NodeStack {
    VmdNode** items;
    size_t len;
    size_t cap;
} NodeStack;

static bool node_stack_push(NodeStack* stack, VmdNode* node) {
    if (stack->len == stack->cap) {
        size_t new_cap = (stack->cap == 0) ? 16 : stack->cap * 2;
        VmdNode** new_items = (VmdNode**)realloc(stack->items, new_cap * sizeof(VmdNode*));
        if (new_items == NULL) {
            return false;
        }
        stack->items = new_items;
        stack->cap = new_cap;
    }
    stack->items[stack->len++] = node;
    return true;
}

static void node_stack_pop(NodeStack* stack) {
    if (stack->len > 0) {
        stack->len--;
    }
}

static VmdNode* node_stack_top(const NodeStack* stack) {
    return (stack->len > 0) ? stack->items[stack->len - 1] : NULL;
}

static void node_stack_free(NodeStack* stack) {
    free(stack->items);
    stack->items = NULL;
    stack->len = 0;
    stack->cap = 0;
}

typedef struct ParserState {
    VmdArena* arena;
    NodeStack stack;
    bool oom;
} ParserState;

// Copies `length` bytes of `data` into the arena. The tree never points into
// the input buffer of vmd_parse nor into the (sometimes temporary) buffers of
// md4c: a VmdStringView always lives in the arena of its document.
static VmdStringView copy_text(VmdArena* arena, const char* data, size_t length) {
    VmdStringView view = {0};
    if (length == 0) {
        return view;
    }
    char* copy = (char*)vmd_arena_alloc(arena, length);
    if (copy == NULL) {
        return view;  // data stays NULL: the caller detects it because length > 0
    }
    memcpy(copy, data, length);
    view.data = copy;
    view.length = length;
    return view;
}

// Writes `cp` as UTF-8 into `out` and returns the number of bytes (1-4).
static size_t encode_utf8(unsigned cp, char* out) {
    if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        cp = 0xFFFD;
    }
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18));
    out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
    out[3] = (char)(0x80 | (cp & 0x3F));
    return 4;
}

// Decodes a complete HTML entity ("&amp;", "&#233;", "&#xE9;") into `out`
// (at least 8 bytes). Returns 0 if it is not recognised.
static size_t decode_entity(const char* text, size_t size, char* out) {
    if (size < 3 || text[0] != '&' || text[size - 1] != ';') {
        return 0;
    }
    if (text[1] == '#') {
        const bool hex = text[2] == 'x' || text[2] == 'X';
        unsigned cp = 0;
        for (size_t i = hex ? 3 : 2; i + 1 < size; ++i) {
            const char c = text[i];
            unsigned digit;
            if (c >= '0' && c <= '9') {
                digit = (unsigned)(c - '0');
            } else if (hex && c >= 'a' && c <= 'f') {
                digit = (unsigned)(c - 'a') + 10u;
            } else if (hex && c >= 'A' && c <= 'F') {
                digit = (unsigned)(c - 'A') + 10u;
            } else {
                return 0;
            }
            if (cp <= 0x10FFFF) {
                cp = cp * (hex ? 16u : 10u) + digit;
            }
        }
        return encode_utf8(cp, out);
    }
    const ENTITY* entity = entity_lookup(text, size);
    if (entity == NULL) {
        return 0;
    }
    size_t n = encode_utf8(entity->codepoints[0], out);
    if (entity->codepoints[1] != 0) {
        n += encode_utf8(entity->codepoints[1], out + n);
    }
    return n;
}

size_t vmd_decode_entities(const char* data, size_t length, char* copy) {
    size_t out = 0;
    for (size_t i = 0; i < length;) {
        if (data[i] == '&') {
            size_t end = i + 1;
            while (end < length && end - i < 34 && data[end] != ';') {
                ++end;
            }
            if (end < length && data[end] == ';') {
                char decoded[8];
                const size_t n = decode_entity(data + i, end - i + 1, decoded);
                if (n > 0) {
                    memcpy(copy + out, decoded, n);
                    out += n;
                    i = end + 1;
                    continue;
                }
            }
        }
        copy[out++] = data[i++];
    }
    return out;
}

// Like copy_text(), but decoding entities (link and image targets, which md4c
// delivers undecoded).
static VmdStringView copy_attribute(VmdArena* arena, const char* data, size_t length) {
    VmdStringView view = {0};
    if (length == 0) {
        return view;
    }
    // An entity is at least as long as its UTF-8 except for a couple of cases with
    // two code points: twice the space is always enough.
    char* copy = (char*)vmd_arena_alloc(arena, length * 2);
    if (copy == NULL) {
        return view;
    }
    view.data = copy;
    view.length = vmd_decode_entities(data, length, copy);
    return view;
}

// Maps an MD_BLOCKTYPE to a VmdNodeType. Returns false for types with no node
// of their own: MD_BLOCK_DOC (the root exists before md_parse runs) and
// MD_BLOCK_THEAD/TBODY (the table model has no head or body; rows hang from
// VMD_NODE_TABLE). The caller treats them as transparent: no node is created
// and the children attach to the current parent.
static bool map_block_type(MD_BLOCKTYPE type, VmdNodeType* out) {
    switch (type) {
        case MD_BLOCK_H:
            *out = VMD_NODE_HEADING;
            return true;
        case MD_BLOCK_P:
            *out = VMD_NODE_PARAGRAPH;
            return true;
        case MD_BLOCK_CODE:
            *out = VMD_NODE_CODE_BLOCK;
            return true;
        case MD_BLOCK_UL:
        case MD_BLOCK_OL:
            *out = VMD_NODE_LIST;
            return true;
        case MD_BLOCK_LI:
            *out = VMD_NODE_LIST_ITEM;
            return true;
        case MD_BLOCK_TABLE:
            *out = VMD_NODE_TABLE;
            return true;
        case MD_BLOCK_TR:
            *out = VMD_NODE_TABLE_ROW;
            return true;
        case MD_BLOCK_TH:
        case MD_BLOCK_TD:
            *out = VMD_NODE_TABLE_CELL;
            return true;
        case MD_BLOCK_QUOTE:
            *out = VMD_NODE_BLOCKQUOTE;
            return true;
        case MD_BLOCK_HR:
            *out = VMD_NODE_THEMATIC_BREAK;
            return true;
        case MD_BLOCK_HTML:
            *out = VMD_NODE_HTML_BLOCK;
            return true;
        case MD_BLOCK_DOC:
        case MD_BLOCK_THEAD:
        case MD_BLOCK_TBODY:
        default:
            return false;
    }
}

// Like map_block_type() for spans. MD_SPAN_WIKILINK and MD_SPAN_U have no
// mapping yet (transparent).
static bool map_span_type(MD_SPANTYPE type, VmdNodeType* out) {
    switch (type) {
        case MD_SPAN_EM:
            *out = VMD_NODE_EMPHASIS;
            return true;
        case MD_SPAN_STRONG:
            *out = VMD_NODE_STRONG;
            return true;
        case MD_SPAN_A:
            *out = VMD_NODE_LINK;
            return true;
        case MD_SPAN_IMG:
            *out = VMD_NODE_IMAGE;
            return true;
        case MD_SPAN_CODE:
            *out = VMD_NODE_CODE_SPAN;
            return true;
        case MD_SPAN_LATEXMATH:
        case MD_SPAN_LATEXMATH_DISPLAY:
            *out = VMD_NODE_MATH;
            return true;
        case MD_SPAN_DEL:
            *out = VMD_NODE_STRIKETHROUGH;
            return true;
        default:
            return false;
    }
}

/* Nesting levels that are kept. The tree is walked recursively: without a
 * limit, a file with thousands of nested quotes or lists overflows the stack.
 * Deeper content stays at the last accepted level. */
#define VMD_MAX_DEPTH 100

/* Can it contain another of its kind? The other blocks do not nest without
 * these. */
static bool too_deep(const ParserState* state, MD_BLOCKTYPE type, const VmdNode* parent) {
    if (type == MD_BLOCK_LI) {
        return parent == NULL || parent->type != VMD_NODE_LIST;
    }
    return (type == MD_BLOCK_QUOTE || type == MD_BLOCK_UL || type == MD_BLOCK_OL) &&
           state->stack.len >= VMD_MAX_DEPTH;
}

static int on_enter_block(MD_BLOCKTYPE type, void* detail, void* userdata) {
    ParserState* state = (ParserState*)userdata;
    VmdNode* parent = node_stack_top(&state->stack);

    VmdNodeType mapped;
    if (!map_block_type(type, &mapped) || too_deep(state, type, parent)) {
        // Transparent: push the current parent again so that on_leave_block stays
        // balanced, without creating a node.
        if (!node_stack_push(&state->stack, parent)) {
            state->oom = true;
            return -1;
        }
        return 0;
    }

    VmdNode* node = vmd_ast_new_node(state->arena, mapped);
    if (node == NULL) {
        state->oom = true;
        return -1;
    }

    if (type == MD_BLOCK_H) {
        const MD_BLOCK_H_DETAIL* h_detail = (const MD_BLOCK_H_DETAIL*)detail;
        vmd_ast_set_detail(node, h_detail->level);
    } else if (type == MD_BLOCK_UL) {
        // Convention: detail=0 for unordered lists (UL).
        vmd_ast_set_detail(node, 0);
    } else if (type == MD_BLOCK_OL) {
        // Convention: detail=start for ordered lists (OL).
        const MD_BLOCK_OL_DETAIL* ol_detail = (const MD_BLOCK_OL_DETAIL*)detail;
        vmd_ast_set_detail(node, ol_detail->start);
        node->flags |= VMD_FLAG_ORDERED;
    } else if (type == MD_BLOCK_LI) {
        const MD_BLOCK_LI_DETAIL* li_detail = (const MD_BLOCK_LI_DETAIL*)detail;
        if (li_detail->is_task) {
            node->flags |= VMD_FLAG_TASK;
            if (li_detail->task_mark != ' ') {
                node->flags |= VMD_FLAG_TASK_CHECKED;
            }
        }
    } else if (type == MD_BLOCK_CODE) {
        // The text of a CODE_BLOCK node is the language; the code is in its children.
        const MD_BLOCK_CODE_DETAIL* code_detail = (const MD_BLOCK_CODE_DETAIL*)detail;
        vmd_ast_set_text(
            node, copy_attribute(state->arena, code_detail->lang.text, code_detail->lang.size));
    } else if (type == MD_BLOCK_TH || type == MD_BLOCK_TD) {
        const MD_BLOCK_TD_DETAIL* td_detail = (const MD_BLOCK_TD_DETAIL*)detail;
        vmd_ast_set_detail(node, (unsigned)td_detail->align);
    }

    if (parent != NULL) {
        vmd_ast_append_child(parent, node);
    }
    if (!node_stack_push(&state->stack, node)) {
        state->oom = true;
        return -1;
    }
    return 0;
}

static int on_leave_block(MD_BLOCKTYPE type, void* detail, void* userdata) {
    (void)type;
    (void)detail;
    ParserState* state = (ParserState*)userdata;
    node_stack_pop(&state->stack);
    return 0;
}

static int on_enter_span(MD_SPANTYPE type, void* detail, void* userdata) {
    ParserState* state = (ParserState*)userdata;
    VmdNode* parent = node_stack_top(&state->stack);

    VmdNodeType mapped;
    if (!map_span_type(type, &mapped) || state->stack.len >= 2 * VMD_MAX_DEPTH) {
        if (!node_stack_push(&state->stack, parent)) {
            state->oom = true;
            return -1;
        }
        return 0;
    }

    VmdNode* node = vmd_ast_new_node(state->arena, mapped);
    if (node == NULL) {
        state->oom = true;
        return -1;
    }

    // Links and images keep their URL (href/src) in the `text` field of the
    // container node. The visible text arrives as children through the usual
    // enter_span/text() calls, so there is no conflict: text() is never called on
    // a LINK or IMAGE node itself.
    if (type == MD_SPAN_LATEXMATH_DISPLAY) {
        node->flags |= VMD_FLAG_DISPLAY;
    }
    if (type == MD_SPAN_A) {
        const MD_SPAN_A_DETAIL* a_detail = (const MD_SPAN_A_DETAIL*)detail;
        vmd_ast_set_text(node,
                         copy_attribute(state->arena, a_detail->href.text, a_detail->href.size));
    } else if (type == MD_SPAN_IMG) {
        const MD_SPAN_IMG_DETAIL* img_detail = (const MD_SPAN_IMG_DETAIL*)detail;
        vmd_ast_set_text(node,
                         copy_attribute(state->arena, img_detail->src.text, img_detail->src.size));
    }

    if (parent != NULL) {
        vmd_ast_append_child(parent, node);
    }
    if (!node_stack_push(&state->stack, node)) {
        state->oom = true;
        return -1;
    }
    return 0;
}

static int on_leave_span(MD_SPANTYPE type, void* detail, void* userdata) {
    (void)type;
    (void)detail;
    ParserState* state = (ParserState*)userdata;
    node_stack_pop(&state->stack);
    return 0;
}

static int on_text(MD_TEXTTYPE type, const MD_CHAR* text, MD_SIZE size, void* userdata) {
    ParserState* state = (ParserState*)userdata;
    VmdNode* parent = node_stack_top(&state->stack);
    if (parent == NULL) {
        return 0;  // defensive: cannot happen, the stack always holds the root
    }

    const char* literal = text;
    size_t literal_len = (size_t)size;
    char synth_buf[8];
    VmdNodeType node_type = VMD_NODE_TEXT;

    switch (type) {
        case MD_TEXT_BR:
            synth_buf[0] = '\n';
            literal = synth_buf;
            literal_len = 1;
            break;
        case MD_TEXT_SOFTBR:
            synth_buf[0] = ' ';
            literal = synth_buf;
            literal_len = 1;
            break;
        case MD_TEXT_NULLCHAR: {
            // CommonMark requires replacing NUL with U+FFFD (UTF-8: EF BF BD).
            static const char replacement[3] = {(char)0xEF, (char)0xBF, (char)0xBD};
            literal = replacement;
            literal_len = 3;
            break;
        }
        case MD_TEXT_ENTITY: {
            const size_t n = decode_entity(text, (size_t)size, synth_buf);
            if (n > 0) {
                literal = synth_buf;
                literal_len = n;
            }
            break;
        }
        case MD_TEXT_HTML:
            // Inside an HTML block it is ordinary text; inline, a node of its own.
            if (parent->type != VMD_NODE_HTML_BLOCK) {
                node_type = VMD_NODE_HTML_INLINE;
            }
            break;
        case MD_TEXT_NORMAL:
        case MD_TEXT_CODE:
        case MD_TEXT_LATEXMATH:
        default:
            // literal/literal_len already point at text/size.
            break;
    }

    VmdNode* text_node = vmd_ast_new_node(state->arena, node_type);
    if (text_node == NULL) {
        state->oom = true;
        return -1;
    }

    VmdStringView copied = copy_text(state->arena, literal, literal_len);
    if (literal_len > 0 && copied.data == NULL) {
        state->oom = true;
        return -1;
    }
    vmd_ast_set_text(text_node, copied);
    vmd_ast_append_child(parent, text_node);
    return 0;
}

bool vmd_parser_run(VmdArena* arena, VmdNode* root, const char* text, size_t length) {
    ParserState state;
    state.arena = arena;
    state.oom = false;
    state.stack.items = NULL;
    state.stack.len = 0;
    state.stack.cap = 0;

    if (!node_stack_push(&state.stack, root)) {
        node_stack_free(&state.stack);
        return false;
    }

    MD_PARSER parser;
    memset(&parser, 0, sizeof(parser));
    parser.abi_version = 0;
    // vellum draws alerts and footnotes itself: md4c's own versions stay off.
    parser.flags =
        (MD_DIALECT_GITHUB & ~(MD_FLAG_ADMONITIONS | MD_FLAG_FOOTNOTES)) | MD_FLAG_LATEXMATHSPANS;
    parser.enter_block = on_enter_block;
    parser.leave_block = on_leave_block;
    parser.enter_span = on_enter_span;
    parser.leave_span = on_leave_span;
    parser.text = on_text;
    parser.debug_log = NULL;
    parser.syntax = NULL;

    // md4c uses MD_SIZE (32-bit unsigned) for the input length. A Markdown
    // document edited interactively does not get near that limit, so truncating
    // size_t to MD_SIZE is intentional and not checked.
    int rc = md_parse(text, (MD_SIZE)length, &parser, &state);

    bool ok = (rc == 0) && !state.oom;
    node_stack_free(&state.stack);
    return ok;
}
