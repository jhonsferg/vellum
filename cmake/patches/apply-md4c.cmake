# SPDX-License-Identifier: MIT
# Writes a fixed copy of md4c.c. The submodule itself is left untouched.
#
# md4c 0.5.3 frees memory twice when an allocation fails while it builds the
# attribute of a link, image or code fence (tests/mdcore/test_oom.cpp).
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

# 1. The builder frees its buffers on failure and the caller frees them again.
fix("        free(build->substr_offsets);
    }"
    "        free(build->substr_offsets);
        build->substr_alloc = 0;  /* vellum: safe to call twice */
    }")

# 2. After the first realloc() succeeds the old block is gone: keep the new one.
fix("            free(new_substr_types);
            return -1;"
    "            build->substr_types = new_substr_types;  /* vellum */
            return -1;")

file(WRITE "${OUTPUT}" "${text}")
