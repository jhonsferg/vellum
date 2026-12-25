# SPDX-License-Identifier: MIT
# Spell checker. Built here, statically, so as not to depend on the system
# having it. Used under the MPL 1.1.
include(FetchContent)
FetchContent_Declare(hunspell_source
    URL https://github.com/hunspell/hunspell/releases/download/v1.7.6/hunspell-1.7.6.tar.gz
    URL_HASH SHA256=9c650ace31d4d8cc1da925a9507c3de1d50f1a54857af2f72429f517d5d53467
    SOURCE_SUBDIR no-se-anade  # without its programs or install rules
)
FetchContent_MakeAvailable(hunspell_source)

set(_hunspell ${hunspell_source_SOURCE_DIR}/src/hunspell)
add_library(vellum_hunspell STATIC
  ${_hunspell}/affentry.cxx ${_hunspell}/affixmgr.cxx ${_hunspell}/csutil.cxx
  ${_hunspell}/filemgr.cxx ${_hunspell}/hashmgr.cxx ${_hunspell}/hunspell.cxx
  ${_hunspell}/hunspelltrace.cxx ${_hunspell}/hunzip.cxx ${_hunspell}/phonet.cxx
  ${_hunspell}/replist.cxx ${_hunspell}/suggestmgr.cxx)
target_include_directories(vellum_hunspell SYSTEM PUBLIC ${_hunspell})
target_compile_definitions(vellum_hunspell PUBLIC HUNSPELL_STATIC)
target_compile_options(vellum_hunspell PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/w,-w>)
target_link_libraries(vellum_hunspell PRIVATE vellum_sanitizers)
