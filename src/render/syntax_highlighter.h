// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Syntax highlighting of code blocks. */

#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace vellum::render {

/// @brief Categories of syntax highlighting tokens, which the Theme maps to
/// colours.
enum class SyntaxTokenType {
    Plain,        // Text without highlighting (fallback).
    Keyword,      // Reserved words of the language (if, for, return...).
    String,       // String literals ("...", '...', `...`).
    Comment,      // Comments (//, /* */, #).
    Number,       // Numeric literals (42, 0xFF, 3.14, 1e10).
    Function,     // Function names (calls only: foo(), not declarations).
    Type,         // Built-in types (int, bool, String...).
    Operator,     // Operators (+, -, =, ==, !=...).
    Punctuation,  // Delimiters (, ; { } ( ) [ ]).
    Added,        // Added line of a diff.
    Removed,      // Removed line of a diff.
};

/// @brief A highlighted token with its type and range in the original text.
struct SyntaxToken {
    size_t offset;         ///< Start of the token in the text (bytes).
    size_t length;         ///< Length of the token (bytes).
    SyntaxTokenType type;  ///< Category of the token.
};

/// @brief Hand-written syntax highlighter.
///
/// Detects keywords, strings, comments, numbers and so on for several
/// programming languages, with no need for tree-sitter or external grammars.
///
/// @code
/// SyntaxHighlighter hl;
/// auto tokens = hl.highlight(code_text, "cpp");
/// for (const auto& tok : tokens) { /* style according to tok.type */ }
/// @endcode
class SyntaxHighlighter {
   public:
    virtual ~SyntaxHighlighter() = default;

    /// @brief Highlights `text` as written in `language`.
    /// @return Sorted tokens covering the whole text; a single Plain token if the
    /// language is not supported.
    [[nodiscard]] virtual std::vector<SyntaxToken> highlight(std::string_view text,
                                                             const std::string& language) const;

    /// @brief true if the language has keywords or patterns.
    [[nodiscard]] static bool is_supported_language(const std::string& language);

   private:
    /// @brief Keywords of a language.
    [[nodiscard]] static const std::vector<std::string>& keywords_for(const std::string& lang);

    /// @brief Keyword set of a language (O(1) lookup), cached per language.
    [[nodiscard]] static const std::unordered_set<std::string>& keyword_set_for(
        const std::string& lang);
};

}  // namespace vellum::render
