// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Optional tree-sitter highlighter. */

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "render/syntax_highlighter.h"

namespace vellum::render {

/// @brief Syntax highlighter backed by tree-sitter (a real syntax tree).
///
/// It produces scope-aware tokens only when built with VELLUM_USE_TREE_SITTER=ON
/// and a grammar exists for the language; otherwise it delegates to
/// SyntaxHighlighter::highlight, so it is always safe to use. See ADR 0006.
class TreeSitterHighlighter : public SyntaxHighlighter {
   public:
    TreeSitterHighlighter();
    ~TreeSitterHighlighter() override;

    TreeSitterHighlighter(const TreeSitterHighlighter&) = delete;
    TreeSitterHighlighter& operator=(const TreeSitterHighlighter&) = delete;

    [[nodiscard]] std::vector<SyntaxToken> highlight(std::string_view text,
                                                     const std::string& language) const override;

   private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// @brief The recommended highlighter for this build. Preferred over creating a
/// concrete implementation.
[[nodiscard]] std::unique_ptr<SyntaxHighlighter> create_highlighter();

}  // namespace vellum::render
