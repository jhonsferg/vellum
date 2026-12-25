// SPDX-License-Identifier: MIT
#include "render/html.h"

#include <cctype>

#include "vellum/mdcore.hpp"

namespace vellum::render::html {

namespace {

bool is_space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

bool is_name(char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == ':' || c == '_';
}

char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

// Reads a tag starting at source[pos] == '<'. false if it is not one.
bool read_tag(std::string_view source, size_t& pos, Token& token) {
    size_t i = pos + 1;
    token.kind = Token::Kind::Open;
    if (i < source.size() && source[i] == '/') {
        token.kind = Token::Kind::Close;
        ++i;
    }
    if (i >= source.size() || std::isalpha(static_cast<unsigned char>(source[i])) == 0) {
        return false;
    }
    while (i < source.size() && is_name(source[i])) {
        token.value.push_back(lower(source[i++]));
    }
    while (i < source.size() && source[i] != '>') {
        if (is_space(source[i]) || source[i] == '/') {
            ++i;
            continue;
        }
        std::string name;
        while (i < source.size() && !is_space(source[i]) && source[i] != '=' && source[i] != '>' &&
               source[i] != '/') {
            name.push_back(lower(source[i++]));
        }
        while (i < source.size() && is_space(source[i])) {
            ++i;
        }
        std::string value;
        if (i < source.size() && source[i] == '=') {
            ++i;
            while (i < source.size() && is_space(source[i])) {
                ++i;
            }
            if (i < source.size() && (source[i] == '"' || source[i] == '\'')) {
                const size_t end = source.find(source[i], i + 1);
                if (end == std::string_view::npos) {
                    return false;
                }
                value = source.substr(i + 1, end - i - 1);
                i = end + 1;
            } else {
                while (i < source.size() && !is_space(source[i]) && source[i] != '>') {
                    value.push_back(source[i++]);
                }
            }
        }
        if (!name.empty()) {
            token.attributes[name] = decode_entities(value);
        }
    }
    if (i >= source.size()) {
        return false;
    }
    pos = i + 1;
    return true;
}

}  // namespace

std::string decode_entities(std::string_view text) {
    std::string out(text.size() * 2, '\0');
    out.resize(vmd_decode_entities(text.data(), text.size(), out.data()));
    return out;
}

std::vector<Token> tokenize(std::string_view source) {
    std::vector<Token> tokens;
    std::string text;
    auto flush = [&] {
        if (!text.empty()) {
            tokens.push_back({Token::Kind::Text, decode_entities(text), {}});
            text.clear();
        }
    };
    for (size_t i = 0; i < source.size();) {
        if (source.compare(i, 4, "<!--") == 0) {
            const size_t end = source.find("-->", i + 4);
            i = end == std::string_view::npos ? source.size() : end + 3;
            continue;
        }
        if (source[i] == '<') {
            if (i + 1 < source.size() && (source[i + 1] == '!' || source[i + 1] == '?')) {
                const size_t end = source.find('>', i);
                i = end == std::string_view::npos ? source.size() : end + 1;
                continue;
            }
            Token token;
            size_t next = i;
            if (read_tag(source, next, token)) {
                flush();
                i = next;
                // The content of script/style is never shown.
                if (token.kind == Token::Kind::Open &&
                    (token.value == "script" || token.value == "style")) {
                    const size_t end = source.find("</" + token.value, i);
                    i = end == std::string_view::npos ? source.size() : end;
                    continue;
                }
                tokens.push_back(std::move(token));
                continue;
            }
        }
        text.push_back(source[i++]);
    }
    flush();
    return tokens;
}

}  // namespace vellum::render::html
