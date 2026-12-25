# SPDX-License-Identifier: MIT
# Writes a fixed copy of md4c.c. The submodule itself is left untouched.
#
# md4c only sees a table if its header row starts a block. GitHub also lets a
# table interrupt a paragraph, and README files rely on it.
#
# Usage: cmake -DINPUT=<md4c.c> -DOUTPUT=<file> -P apply-md4c.cmake
file(READ "${INPUT}" text)

# Replaces `find` with `replacement`, and stops if md4c no longer contains it.
function(fix find replacement)
  string(FIND "${text}" "${find}" at)
  if(at EQUAL -1)
    message(FATAL_ERROR "The md4c patch no longer applies:\n${find}")
  endif()
  string(REPLACE "${find}" "${replacement}" text "${text}")
  set(text "${text}" PARENT_SCOPE)
endfunction()

# 1. Accept the underline after several lines if the last one has a pipe.
fix("            if(ctx->current_block != NULL  &&  ctx->current_block->n_lines == 1  &&
                md_is_table_underline(ctx, off, &off, &col_count))"
    "            int vellum_header = 0;  /* vellum */
            if(ctx->current_block != NULL  &&  ctx->current_block->n_lines == 1)
                vellum_header = 1;
            else if(ctx->current_block != NULL) {
                const MD_LINE* last = (const MD_LINE*)
                        ((const char*)ctx->block_bytes + ctx->n_block_bytes) - 1;
                OFF at;
                for(at = last->beg; at < last->end; at++) {
                    if(CH(at) == _T('|'))
                        vellum_header = 1;
                }
            }

            if(vellum_header  &&
                md_is_table_underline(ctx, off, &off, &col_count))")

# 2. End the paragraph before the header row and start the table block there.
fix("        MD_ASSERT(ctx->current_block->n_lines == 1);
        ctx->current_block->type = MD_BLOCK_TABLE;"
    "        if(ctx->current_block->n_lines > 1) {  /* vellum */
            MD_LINE_ANALYSIS header = *line;
            const MD_LINE* last = (const MD_LINE*)
                    ((const char*)ctx->block_bytes + ctx->n_block_bytes) - 1;
            header.type = MD_LINE_TEXT;
            header.beg = last->beg;
            header.end = last->end;
            ctx->current_block->n_lines--;
            ctx->n_block_bytes -= sizeof(MD_LINE);
            MD_CHECK(md_end_current_block(ctx));
            MD_CHECK(md_start_new_block(ctx, &header));
            MD_CHECK(md_add_line_into_current_block(ctx, &header));
        }
        ctx->current_block->type = MD_BLOCK_TABLE;")

file(WRITE "${OUTPUT}" "${text}")
