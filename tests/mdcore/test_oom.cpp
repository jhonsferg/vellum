// SPDX-License-Identifier: MIT
/**
 * @file
 * @brief Fails every allocation of the C parser in turn and checks that nothing
 * stays allocated.
 *
 * The linker redirects malloc, calloc, realloc and free of this binary to the
 * wrappers below (`--wrap`). They only count and fail while armed, and only C
 * code runs in that window: mdcore and md4c.
 */
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <string>

extern "C" {
#include "vellum/mdcore/document.h"

void* __real_malloc(size_t size);
void* __real_calloc(size_t count, size_t size);
void* __real_realloc(void* memory, size_t size);
void __real_free(void* memory);
}

namespace {

bool armed = false;
long allowed = 0;  // allocations that still succeed
long live = 0;     // blocks allocated and not yet released
bool failed = false;

bool refuse() {
    if (!armed) {
        return false;
    }
    if (allowed-- > 0) {
        return false;
    }
    failed = true;
    return true;
}

}  // namespace

extern "C" {

void* __wrap_malloc(size_t size) {
    if (refuse()) {
        return nullptr;
    }
    void* memory = __real_malloc(size);
    live += armed && memory != nullptr;
    return memory;
}

void* __wrap_calloc(size_t count, size_t size) {
    if (refuse()) {
        return nullptr;
    }
    void* memory = __real_calloc(count, size);
    live += armed && memory != nullptr;
    return memory;
}

void* __wrap_realloc(void* old, size_t size) {
    if (refuse()) {
        return nullptr;
    }
    void* memory = __real_realloc(old, size);
    live += armed && old == nullptr && memory != nullptr;
    return memory;
}

void __wrap_free(void* memory) {
    live -= armed && memory != nullptr;
    __real_free(memory);
}
}

TEST_CASE("The parser releases everything when any allocation fails", "[mdcore][oom]") {
    // Enough content to need several arena blocks and a deep node stack.
    std::string text = "# Title &amp; more\n\n| a | b |\n|---|--:|\n| 1 | 2 |\n\n```cpp\nx\n```\n";
    for (int i = 0; i < 200; ++i) {
        text += "> - **item** [link](https://example.org/&copy;) ![image](a.png) $x^2$\n";
    }
    text += std::string(40, '>') + " deep\n";
    // Attributes with entities take md4c's allocating path; more than eight
    // pieces make its arrays grow.
    std::string url = "https://example.org/?";
    for (int i = 0; i < 20; ++i) {
        url += "a&amp;";
    }
    text += "\n[x](" + url + " \"t &lt; u\")\n\n```c&amp;p\ny\n```\n";

    bool succeeded = false;
    int failures = 0;
    for (long attempt = 0; attempt < 10000 && !succeeded; ++attempt) {
        allowed = attempt;
        live = 0;
        failed = false;
        armed = true;
        VmdDocument* document = vmd_parse(text.data(), text.size());
        succeeded = document != nullptr && !failed;
        vmd_document_free(document);
        armed = false;
        failures += failed;
        INFO("failing after " << attempt << " allocations");
        REQUIRE(live == 0);
    }
    CHECK(succeeded);
    CHECK(failures > 5);
}
