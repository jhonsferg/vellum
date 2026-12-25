// SPDX-License-Identifier: MIT
#include "render/tree_sitter_highlighter.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <unordered_set>

#ifdef VELLUM_USE_TREE_SITTER
#include <tree_sitter/api.h>

extern "C" const TSLanguage* tree_sitter_c(void);
extern "C" const TSLanguage* tree_sitter_cpp(void);
#endif

namespace vellum::render {

namespace {

#ifdef VELLUM_USE_TREE_SITTER

// Normalises a language name: lower case, no spaces. Duplicates the logic of
// syntax_highlighter.cpp (an internal detail there) so as not to widen the
// public surface of SyntaxHighlighter.
std::string normalize_language(const std::string& lang) {
    std::string result = lang;
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    auto start = result.find_first_not_of(" \t");
    if (start == std::string::npos) return "";
    auto end = result.find_last_not_of(" \t");
    return result.substr(start, end - start + 1);
}

bool is_word(std::string_view s) {
    if (s.empty()) return false;
    return std::isalpha(static_cast<unsigned char>(s.front())) != 0 || s.front() == '_';
}

const std::unordered_set<std::string_view>& punctuation_tokens() {
    static const std::unordered_set<std::string_view> s = {
        "(", ")", "{", "}", "[", "]", ",", ";", ":",
    };
    return s;
}

const std::unordered_set<std::string_view>& operator_tokens() {
    static const std::unordered_set<std::string_view> s = {
        "+",  "-",  "*",  "/",  "%",  "=",  "==", "!=", "<",   ">",   "<=", ">=",
        "&&", "||", "!",  "&",  "|",  "^",  "~",  "<<", ">>",  "->",  ".",  "::",
        "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>=", "++", "--",
    };
    return s;
}

// Classifies a leaf of the tree-sitter tree (a node without children, the only
// kind that is real text) by its node type. Most grammars name comment, string
// and number nodes consistently ("comment", "*string*", "*number*"), and the
// literal tokens of the grammar (keywords, symbols) have their own text as node
// type ('if', 'return', '+', '(' ...), which detects keywords without a list per
// language.
SyntaxTokenType classify_leaf(std::string_view node_type, size_t end_pos,
                              std::string_view full_text) {
    auto contains = [](std::string_view hay, std::string_view needle) {
        return hay.find(needle) != std::string_view::npos;
    };
    if (contains(node_type, "comment")) return SyntaxTokenType::Comment;
    if (contains(node_type, "string") || contains(node_type, "char_literal")) {
        return SyntaxTokenType::String;
    }
    if (contains(node_type, "number") || contains(node_type, "float") ||
        contains(node_type, "integer")) {
        return SyntaxTokenType::Number;
    }
    if (punctuation_tokens().count(node_type) > 0) return SyntaxTokenType::Punctuation;
    if (operator_tokens().count(node_type) > 0) return SyntaxTokenType::Operator;
    if (node_type == "identifier" || node_type == "field_identifier") {
        size_t peek = end_pos;
        while (peek < full_text.size() && full_text[peek] == ' ') ++peek;
        if (peek < full_text.size() && full_text[peek] == '(') return SyntaxTokenType::Function;
        return SyntaxTokenType::Plain;
    }
    if (node_type == "primitive_type" || node_type == "type_identifier" ||
        node_type == "sized_type_specifier") {
        return SyntaxTokenType::Type;
    }
    if (is_word(node_type)) {
        return SyntaxTokenType::Keyword;
    }
    return SyntaxTokenType::Plain;
}

// Walks the tree in preorder and emits a SyntaxToken per leaf, filling with
// Plain the gaps between leaves (spaces, "extra" tokens) so that the tokens
// cover the whole text.
void visit_leaves(TSNode node, std::string_view text, size_t& cursor_pos,
                  std::vector<SyntaxToken>& tokens) {
    uint32_t child_count = ts_node_child_count(node);
    if (child_count == 0) {
        uint32_t start = ts_node_start_byte(node);
        uint32_t end = ts_node_end_byte(node);
        if (end <= start) return;
        if (start > cursor_pos) {
            tokens.push_back({cursor_pos, start - cursor_pos, SyntaxTokenType::Plain});
        }
        std::string node_type = ts_node_type(node);
        tokens.push_back({start, end - start, classify_leaf(node_type, end, text)});
        cursor_pos = end;
        return;
    }
    for (uint32_t i = 0; i < child_count; ++i) {
        visit_leaves(ts_node_child(node, i), text, cursor_pos, tokens);
    }
}

#endif  // VELLUM_USE_TREE_SITTER

}  // namespace

struct TreeSitterHighlighter::Impl {
#ifdef VELLUM_USE_TREE_SITTER
    TSParser* parser = nullptr;
    std::unordered_map<std::string, const TSLanguage*> languages;

    Impl() : parser(ts_parser_new()) {
        languages["c"] = tree_sitter_c();
        languages["h"] = tree_sitter_c();
        languages["cpp"] = tree_sitter_cpp();
        languages["c++"] = tree_sitter_cpp();
        languages["cxx"] = tree_sitter_cpp();
        languages["cc"] = tree_sitter_cpp();
        languages["hpp"] = tree_sitter_cpp();
    }

    ~Impl() {
        if (parser != nullptr) ts_parser_delete(parser);
    }
#endif
};

TreeSitterHighlighter::TreeSitterHighlighter() : impl_(std::make_unique<Impl>()) {}

TreeSitterHighlighter::~TreeSitterHighlighter() = default;

std::vector<SyntaxToken> TreeSitterHighlighter::highlight(std::string_view text,
                                                          const std::string& language) const {
#ifdef VELLUM_USE_TREE_SITTER
    if (text.empty()) return {};

    std::string normalized = normalize_language(language);
    auto it = impl_->languages.find(normalized);
    if (it == impl_->languages.end()) {
        return SyntaxHighlighter::highlight(text, language);
    }

    ts_parser_set_language(impl_->parser, it->second);
    TSTree* tree = ts_parser_parse_string(impl_->parser, nullptr, text.data(),
                                          static_cast<uint32_t>(text.size()));
    if (tree == nullptr) {
        return SyntaxHighlighter::highlight(text, language);
    }

    std::vector<SyntaxToken> tokens;
    size_t cursor_pos = 0;
    visit_leaves(ts_tree_root_node(tree), text, cursor_pos, tokens);
    if (cursor_pos < text.size()) {
        tokens.push_back({cursor_pos, text.size() - cursor_pos, SyntaxTokenType::Plain});
    }

    ts_tree_delete(tree);
    return tokens;
#else
    // Without tree-sitter compiled in, TreeSitterHighlighter is a transparent alias
    // of the manual scanning: same behaviour, no extra cost. The rest of the code
    // can always use create_highlighter() without branching on
    // VELLUM_USE_TREE_SITTER.
    return SyntaxHighlighter::highlight(text, language);
#endif
}

std::unique_ptr<SyntaxHighlighter> create_highlighter() {
#ifdef VELLUM_USE_TREE_SITTER
    return std::make_unique<TreeSitterHighlighter>();
#else
    return std::make_unique<SyntaxHighlighter>();
#endif
}

}  // namespace vellum::render
