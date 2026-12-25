// SPDX-License-Identifier: MIT
#include "render/syntax_highlighter.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>
#include <unordered_set>

namespace vellum::render {

namespace {

// ─── Keywords per language ──────────────────────────────────────

const std::vector<std::string>& keywords_c() {
    static const std::vector<std::string> k = {
        "auto",    "break",  "case",     "char",   "const",    "continue", "default",
        "do",      "double", "else",     "enum",   "extern",   "float",    "for",
        "goto",    "if",     "inline",   "int",    "long",     "register", "restrict",
        "return",  "short",  "signed",   "sizeof", "static",   "struct",   "switch",
        "typedef", "union",  "unsigned", "void",   "volatile", "while",
    };
    return k;
}

const std::vector<std::string>& keywords_cpp() {
    static const std::vector<std::string> k = {
        "auto",        "break",
        "case",        "char",
        "const",       "continue",
        "default",     "do",
        "double",      "else",
        "enum",        "extern",
        "float",       "for",
        "goto",        "if",
        "inline",      "int",
        "long",        "register",
        "restrict",    "return",
        "short",       "signed",
        "sizeof",      "static",
        "struct",      "switch",
        "typedef",     "union",
        "unsigned",    "void",
        "volatile",    "while",
        "alignas",     "alignof",
        "and",         "asm",
        "bitand",      "bitor",
        "bool",        "catch",
        "char8_t",     "char16_t",
        "char32_t",    "class",
        "co_await",    "co_return",
        "co_yield",    "compl",
        "concept",     "consteval",
        "constexpr",   "constinit",
        "const_cast",  "decltype",
        "delete",      "dynamic_cast",
        "explicit",    "export",
        "false",       "final",
        "friend",      "mutable",
        "namespace",   "new",
        "noexcept",    "not",
        "nullptr",     "operator",
        "private",     "protected",
        "public",      "reinterpret_cast",
        "requires",    "static_assert",
        "static_cast", "template",
        "this",        "thread_local",
        "throw",       "true",
        "try",         "typeid",
        "typename",    "using",
        "virtual",     "wchar_t",
        "xor",
    };
    return k;
}

const std::vector<std::string>& keywords_python() {
    static const std::vector<std::string> k = {
        "False", "None",     "True",  "and",    "as",   "assert", "async",  "await",    "break",
        "class", "continue", "def",   "del",    "elif", "else",   "except", "finally",  "for",
        "from",  "global",   "if",    "import", "in",   "is",     "lambda", "nonlocal", "not",
        "or",    "pass",     "raise", "return", "try",  "while",  "with",   "yield",
    };
    return k;
}

const std::vector<std::string>& keywords_rust() {
    static const std::vector<std::string> k = {
        "as",   "async",  "await",  "break", "const",  "continue", "crate", "dyn",
        "else", "enum",   "extern", "false", "fn",     "for",      "if",    "impl",
        "in",   "let",    "loop",   "match", "mod",    "move",     "mut",   "pub",
        "ref",  "return", "self",   "Self",  "static", "struct",   "super", "trait",
        "true", "type",   "unsafe", "use",   "where",  "while",
    };
    return k;
}

const std::vector<std::string>& keywords_javascript() {
    static const std::vector<std::string> k = {
        "abstract",  "arguments", "async",        "await",     "boolean", "break",      "byte",
        "case",      "catch",     "char",         "class",     "const",   "continue",   "debugger",
        "default",   "delete",    "do",           "double",    "else",    "enum",       "export",
        "extends",   "false",     "final",        "finally",   "float",   "for",        "function",
        "goto",      "if",        "implements",   "import",    "in",      "instanceof", "int",
        "interface", "let",       "long",         "native",    "new",     "null",       "of",
        "package",   "private",   "protected",    "public",    "return",  "short",      "static",
        "super",     "switch",    "synchronized", "this",      "throw",   "throws",     "transient",
        "true",      "try",       "typeof",       "undefined", "var",     "void",       "volatile",
        "while",     "with",      "yield",
    };
    return k;
}

const std::vector<std::string>& keywords_typescript() {
    static const std::vector<std::string> k = {
        "abstract",  "arguments", "async",        "await",     "boolean", "break",      "byte",
        "case",      "catch",     "char",         "class",     "const",   "continue",   "debugger",
        "default",   "delete",    "do",           "double",    "else",    "enum",       "export",
        "extends",   "false",     "final",        "finally",   "float",   "for",        "function",
        "goto",      "if",        "implements",   "import",    "in",      "instanceof", "int",
        "interface", "let",       "long",         "native",    "new",     "null",       "of",
        "package",   "private",   "protected",    "public",    "return",  "short",      "static",
        "super",     "switch",    "synchronized", "this",      "throw",   "throws",     "transient",
        "true",      "try",       "typeof",       "undefined", "var",     "void",       "volatile",
        "while",     "with",      "yield",        "any",       "unknown", "never",      "object",
        "string",    "number",    "symbol",       "bigint",    "type",    "is",         "keyof",
        "readonly",  "as",        "satisfies",    "override",  "declare", "namespace",  "module",
    };
    return k;
}

const std::vector<std::string>& keywords_go() {
    static const std::vector<std::string> k = {
        "break",      "case",        "chan",    "const",   "continue", "default", "defer",
        "else",       "fallthrough", "for",     "func",    "go",       "goto",    "if",
        "import",     "interface",   "map",     "package", "range",    "return",  "select",
        "struct",     "switch",      "type",    "var",     "bool",     "byte",    "complex64",
        "complex128", "error",       "float32", "float64", "int",      "int8",    "int16",
        "int32",      "int64",       "rune",    "string",  "uint",     "uint8",   "uint16",
        "uint32",     "uint64",      "uintptr", "true",    "false",    "iota",    "nil",
    };
    return k;
}

const std::vector<std::string>& keywords_java() {
    static const std::vector<std::string> k = {
        "abstract", "assert", "boolean",    "break",     "byte",       "case",      "catch",
        "char",     "class",  "const",      "continue",  "default",    "do",        "double",
        "else",     "enum",   "extends",    "final",     "finally",    "float",     "for",
        "goto",     "if",     "implements", "import",    "instanceof", "int",       "interface",
        "long",     "native", "new",        "package",   "private",    "protected", "public",
        "return",   "short",  "static",     "strictfp",  "super",      "switch",    "synchronized",
        "this",     "throw",  "throws",     "transient", "try",        "void",      "volatile",
        "while",    "true",   "false",      "null",
    };
    return k;
}

const std::vector<std::string>& keywords_bash() {
    static const std::vector<std::string> k = {
        "if",    "then",   "else",   "elif",  "fi",      "case",     "esac",   "for",
        "while", "until",  "do",     "done",  "in",      "function", "return", "exit",
        "local", "export", "source", "echo",  "printf",  "read",     "test",   "exec",
        "trap",  "set",    "unset",  "shift", "declare", "typeset",
    };
    return k;
}

const std::vector<std::string>& keywords_json() {
    static const std::vector<std::string> k = {};
    return k;
}

const std::vector<std::string>& keywords_lua() {
    static const std::vector<std::string> k = {
        "and",      "break",  "do",   "else", "elseif", "end",   "false", "for",
        "function", "goto",   "if",   "in",   "local",  "nil",   "not",   "or",
        "repeat",   "return", "then", "true", "until",  "while",
    };
    return k;
}

const std::vector<std::string>& keywords_sql() {
    static const std::vector<std::string> k = {
        "select", "from",    "where",  "insert",   "into",       "values",  "update", "set",
        "delete", "create",  "table",  "drop",     "alter",      "index",   "view",   "join",
        "left",   "right",   "inner",  "outer",    "on",         "and",     "or",     "not",
        "null",   "is",      "in",     "like",     "between",    "group",   "by",     "order",
        "having", "limit",   "offset", "distinct", "as",         "union",   "all",    "asc",
        "desc",   "primary", "key",    "foreign",  "references", "default", "exists", "case",
        "when",   "then",    "else",   "end",      "with",       "begin",   "commit", "rollback",
    };
    return k;
}

const std::vector<std::string>& keywords_data() {
    static const std::vector<std::string> k = {"true", "false", "null", "yes", "no", "on", "off"};
    return k;
}

const std::vector<std::string>& keywords_ruby() {
    static const std::vector<std::string> k = {
        "BEGIN",  "END",   "alias",  "and",   "begin", "break",   "case",  "class",
        "def",    "do",    "else",   "elsif", "end",   "ensure",  "false", "for",
        "if",     "in",    "module", "next",  "nil",   "not",     "or",    "redo",
        "rescue", "retry", "return", "self",  "super", "then",    "true",  "undef",
        "unless", "until", "when",   "while", "yield", "require",
    };
    return k;
}

const std::vector<std::string>& keywords_cmake() {
    static const std::vector<std::string> k = {
        "if",       "else",        "elseif",  "endif",    "foreach", "endforeach",
        "function", "endfunction", "macro",   "endmacro", "while",   "endwhile",
        "set",      "include",     "project", "option",   "return",  "message",
    };
    return k;
}

const std::vector<std::string>& keywords_docker() {
    static const std::vector<std::string> k = {
        "FROM", "RUN", "CMD",     "COPY",  "ADD",        "ENV",    "ARG",   "EXPOSE",
        "USER", "AS",  "WORKDIR", "LABEL", "ENTRYPOINT", "VOLUME", "SHELL", "HEALTHCHECK",
    };
    return k;
}

// ─── Language aliases → keywords ────────────────────────

using KeywordVec = std::vector<std::string>;
using KeywordMap = std::unordered_map<std::string, KeywordVec>;

const KeywordMap& keyword_map() {
    static const KeywordMap m = {
        {"c", keywords_c()},
        {"cpp", keywords_cpp()},
        {"c++", keywords_cpp()},
        {"cxx", keywords_cpp()},
        {"cc", keywords_cpp()},
        {"h", keywords_c()},
        {"hpp", keywords_cpp()},
        {"python", keywords_python()},
        {"py", keywords_python()},
        {"rust", keywords_rust()},
        {"rs", keywords_rust()},
        {"javascript", keywords_javascript()},
        {"js", keywords_javascript()},
        {"typescript", keywords_typescript()},
        {"ts", keywords_typescript()},
        {"go", keywords_go()},
        {"golang", keywords_go()},
        {"java", keywords_java()},
        {"bash", keywords_bash()},
        {"sh", keywords_bash()},
        {"shell", keywords_bash()},
        {"zsh", keywords_bash()},
        {"json", keywords_json()},
        {"lua", keywords_lua()},
        {"sql", keywords_sql()},
        {"yaml", keywords_data()},
        {"yml", keywords_data()},
        {"toml", keywords_data()},
        {"ini", keywords_data()},
        {"ruby", keywords_ruby()},
        {"rb", keywords_ruby()},
        {"cmake", keywords_cmake()},
        {"dockerfile", keywords_docker()},
        {"diff", {}},
        {"patch", {}},
    };
    return m;
}

// Normalises a language name: lower case, no spaces.
std::string normalize_language(const std::string& lang) {
    std::string result = lang;
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    auto start = result.find_first_not_of(" \t");
    if (start == std::string::npos) return "";
    auto end = result.find_last_not_of(" \t");
    return result.substr(start, end - start + 1);
}

// Whether `text` at `pos` is a whole keyword.
bool is_keyword_at(const std::string& text, size_t pos, size_t len,
                   const std::unordered_set<std::string>& kw_set) {
    if (pos > 0 && std::isalnum(static_cast<unsigned char>(text[pos - 1]))) {
        return false;
    }
    size_t end = pos + len;
    if (end < text.size() && std::isalnum(static_cast<unsigned char>(text[end]))) {
        return false;
    }
    return kw_set.count(text.substr(pos, len)) > 0;
}

// Builds a keyword set for fast lookup.
std::unordered_set<std::string> build_keyword_set(const std::vector<std::string>& kws) {
    return std::unordered_set<std::string>(kws.begin(), kws.end());
}

}  // namespace

// ─── Public API ──────────────────────────────────────────────────

bool SyntaxHighlighter::is_supported_language(const std::string& language) {
    std::string lang = normalize_language(language);
    return keyword_map().count(lang) > 0;
}

const std::vector<std::string>& SyntaxHighlighter::keywords_for(const std::string& lang) {
    std::string normalized = normalize_language(lang);
    auto it = keyword_map().find(normalized);
    if (it != keyword_map().end()) {
        return it->second;
    }
    static const std::vector<std::string> empty;
    return empty;
}

const std::unordered_set<std::string>& SyntaxHighlighter::keyword_set_for(const std::string& lang) {
    static std::unordered_map<std::string, std::unordered_set<std::string>> cache;
    std::string normalized = normalize_language(lang);
    auto it = cache.find(normalized);
    if (it != cache.end()) {
        return it->second;
    }
    cache[normalized] = build_keyword_set(keywords_for(normalized));
    return cache[normalized];
}

std::vector<SyntaxToken> SyntaxHighlighter::highlight(std::string_view text,
                                                      const std::string& language) const {
    std::vector<SyntaxToken> tokens;
    if (text.empty()) {
        return tokens;
    }

    std::string normalized = normalize_language(language);
    if (normalized == "diff" || normalized == "patch") {
        for (size_t start = 0; start < text.size();) {
            const size_t end = std::min(text.find('\n', start), text.size() - 1) + 1;
            const char first = text[start];
            tokens.push_back({start, end - start,
                              first == '+'   ? SyntaxTokenType::Added
                              : first == '-' ? SyntaxTokenType::Removed
                              : first == '@' ? SyntaxTokenType::Function
                                             : SyntaxTokenType::Plain});
            start = end;
        }
        return tokens;
    }
    const bool is_data =
        normalized == "yaml" || normalized == "yml" || normalized == "toml" || normalized == "ini";
    const bool is_sql = normalized == "sql";
    const auto& kw_set = keyword_set_for(normalized);
    const bool has_keywords = !kw_set.empty();
    const bool uses_hash_comments =
        (normalized == "python" || normalized == "bash" || normalized == "sh" ||
         normalized == "shell" || normalized == "zsh" || normalized == "r" ||
         normalized == "ruby" || normalized == "rb" || normalized == "perl" ||
         normalized == "cmake" || normalized == "dockerfile" || is_data);

    const char* d = text.data();
    const size_t len = text.size();
    size_t pos = 0;

    auto is_ident_start = [](char ch) -> bool {
        return (ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z') || ch == '_';
    };
    auto is_ident_char = [&is_ident_start](char ch) -> bool {
        return is_ident_start(ch) || (ch >= '0' && ch <= '9');
    };
    auto is_hex_digit = [](char ch) -> bool {
        return (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') || (ch >= 'a' && ch <= 'f');
    };

    while (pos < len) {
        char c = d[pos];

        // --- Strings ---
        if (c == '"' || c == '\'' || c == '`') {
            char quote = c;
            size_t start = pos++;
            while (pos < len && d[pos] != quote) {
                if (d[pos] == '\\' && pos + 1 < len) {
                    pos += 2;
                } else {
                    ++pos;
                }
            }
            if (pos < len) ++pos;
            tokens.push_back({start, pos - start, SyntaxTokenType::String});
            continue;
        }

        // --- Comments -- (SQL, Lua) ---
        if (c == '-' && pos + 1 < len && d[pos + 1] == '-' && (is_sql || normalized == "lua")) {
            size_t start = pos;
            while (pos < len && d[pos] != '\n') ++pos;
            tokens.push_back({start, pos - start, SyntaxTokenType::Comment});
            continue;
        }

        // --- Block comments /* ... */ ---
        if (c == '/' && pos + 1 < len && d[pos + 1] == '*') {
            size_t start = pos;
            pos += 2;
            while (pos + 1 < len && !(d[pos] == '*' && d[pos + 1] == '/')) {
                ++pos;
            }
            pos += 2;
            tokens.push_back({start, pos - start, SyntaxTokenType::Comment});
            continue;
        }

        // --- Line comments // ---
        if (c == '/' && pos + 1 < len && d[pos + 1] == '/') {
            size_t start = pos;
            while (pos < len && d[pos] != '\n') ++pos;
            tokens.push_back({start, pos - start, SyntaxTokenType::Comment});
            continue;
        }

        // --- Hash comments # (Python, Bash, etc.) ---
        if (c == '#' && uses_hash_comments) {
            size_t start = pos;
            while (pos < len && d[pos] != '\n') ++pos;
            tokens.push_back({start, pos - start, SyntaxTokenType::Comment});
            continue;
        }

        // --- Numbers ---
        if ((c >= '0' && c <= '9') ||
            (c == '.' && pos + 1 < len && d[pos + 1] >= '0' && d[pos + 1] <= '9')) {
            size_t start = pos;
            if (c == '0' && pos + 1 < len && (d[pos + 1] == 'x' || d[pos + 1] == 'X')) {
                pos += 2;
                while (pos < len && is_hex_digit(d[pos])) ++pos;
            } else if (c == '0' && pos + 1 < len && (d[pos + 1] == 'o' || d[pos + 1] == 'O')) {
                pos += 2;
                while (pos < len && d[pos] >= '0' && d[pos] <= '7') ++pos;
            } else if (c == '0' && pos + 1 < len && (d[pos + 1] == 'b' || d[pos + 1] == 'B')) {
                pos += 2;
                while (pos < len && (d[pos] == '0' || d[pos] == '1')) ++pos;
            } else {
                while (pos < len && d[pos] >= '0' && d[pos] <= '9') ++pos;
                if (pos < len && d[pos] == '.') {
                    ++pos;
                    while (pos < len && d[pos] >= '0' && d[pos] <= '9') ++pos;
                }
                if (pos < len && (d[pos] == 'e' || d[pos] == 'E')) {
                    ++pos;
                    if (pos < len && (d[pos] == '+' || d[pos] == '-')) ++pos;
                    while (pos < len && d[pos] >= '0' && d[pos] <= '9') ++pos;
                }
            }
            while (pos < len && (d[pos] == 'L' || d[pos] == 'l' || d[pos] == 'U' || d[pos] == 'u' ||
                                 d[pos] == 'F' || d[pos] == 'f')) {
                ++pos;
            }
            tokens.push_back({start, pos - start, SyntaxTokenType::Number});
            continue;
        }

        // --- Identifiers / Keywords / Functions ---
        if (is_ident_start(c)) {
            size_t start = pos;
            while (pos < len && is_ident_char(d[pos])) ++pos;
            size_t id_len = pos - start;

            bool is_func = false;
            {
                size_t peek = pos;
                while (peek < len && d[peek] == ' ') ++peek;
                if (peek < len && d[peek] == '(') is_func = true;
            }

            std::string id_text(d + start, id_len);
            if (is_sql) {
                std::transform(id_text.begin(), id_text.end(), id_text.begin(),
                               [](unsigned char ch) { return std::tolower(ch); });
            }
            // In YAML/TOML/INI, "key:" and "key =" are highlighted separately.
            size_t after = pos;
            while (after < len && d[after] == ' ') ++after;
            if (is_data && after < len && (d[after] == ':' || d[after] == '=')) {
                tokens.push_back({start, id_len, SyntaxTokenType::Type});
            } else if (has_keywords && is_keyword_at(id_text, 0, id_len, kw_set)) {
                tokens.push_back({start, id_len, SyntaxTokenType::Keyword});
            } else if (is_func) {
                tokens.push_back({start, id_len, SyntaxTokenType::Function});
            } else {
                tokens.push_back({start, id_len, SyntaxTokenType::Plain});
            }
            continue;
        }

        // --- Operators (multi-char first) ---
        if (pos + 1 < len) {
            char c2 = d[pos + 1];
            if ((c == '=' && c2 == '=') || (c == '!' && c2 == '=') || (c == '<' && c2 == '=') ||
                (c == '>' && c2 == '=') || (c == '&' && c2 == '&') || (c == '|' && c2 == '|') ||
                (c == '<' && c2 == '<') || (c == '>' && c2 == '>')) {
                tokens.push_back({pos, 2, SyntaxTokenType::Operator});
                pos += 2;
                continue;
            }
        }
        if (c == '+' || c == '-' || c == '*' || c == '/' || c == '%' || c == '=' || c == '<' ||
            c == '>' || c == '!' || c == '&' || c == '|' || c == '^' || c == '~') {
            tokens.push_back({pos, 1, SyntaxTokenType::Operator});
            ++pos;
            continue;
        }

        // --- Punctuation ---
        if (c == ',' || c == ';' || c == ':' || c == '{' || c == '}' || c == '(' || c == ')' ||
            c == '[' || c == ']') {
            tokens.push_back({pos, 1, SyntaxTokenType::Punctuation});
            ++pos;
            continue;
        }

        // --- Whitespace / newlines / others: Plain ---
        tokens.push_back({pos, 1, SyntaxTokenType::Plain});
        ++pos;
    }

    return tokens;
}

}  // namespace vellum::render
