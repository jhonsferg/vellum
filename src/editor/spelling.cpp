// SPDX-License-Identifier: MIT
#include "editor/spelling.h"

#include <algorithm>
#include <fstream>
#include <hunspell.hxx>
#include <map>
#include <system_error>

namespace vellum::editor {

namespace {

constexpr size_t kMaxLine = 20000;
constexpr size_t kMaxWord = 60;
constexpr std::string_view kApostrophe = "\xE2\x80\x99";  // ’

struct Letter {
    size_t length = 0;  // in bytes; 0 if it is not a letter
    bool upper = false;
};

// Letters of the alphabets that have a dictionary: Latin, Greek, Cyrillic,
// Hebrew, Arabic, Devanagari and Bengali (with their vowels and combining marks).
Letter letter_at(std::string_view text, size_t i) {
    const auto lead = static_cast<unsigned char>(text[i]);
    if (lead < 0x80) {
        const bool upper = lead >= 'A' && lead <= 'Z';
        return {upper || (lead >= 'a' && lead <= 'z') ? 1U : 0U, upper};
    }
    const size_t length = (lead & 0xE0U) == 0xC0U ? 2 : (lead & 0xF0U) == 0xE0U ? 3 : 0;
    if (length == 0 || i + length > text.size()) {
        return {};
    }
    unsigned code = lead & (length == 2 ? 0x1FU : 0x0FU);
    for (size_t k = 1; k < length; ++k) {
        code = (code << 6) | (static_cast<unsigned char>(text[i + k]) & 0x3FU);
    }
    struct Span {
        unsigned first;
        unsigned last;
    };
    static constexpr Span kLetters[] = {
        {0xC0, 0xD6},   {0xD8, 0xF6},     {0xF8, 0x24F},   {0x300, 0x36F}, {0x386, 0x3FF},
        {0x400, 0x52F}, {0x591, 0x5BD},   {0x5BF, 0x5BF},  {0x5C1, 0x5C2}, {0x5C4, 0x5C5},
        {0x5C7, 0x5F4}, {0x610, 0x61A},   {0x620, 0x65F},  {0x66E, 0x6D3}, {0x6D5, 0x6DC},
        {0x6DF, 0x6E8}, {0x6EA, 0x6EF},   {0x6FA, 0x6FC},  {0x900, 0x963}, {0x971, 0x9E3},
        {0x9F0, 0x9F1}, {0x1E00, 0x1EFF}, {0x200C, 0x200D}};
    for (const Span& span : kLetters) {
        if (code >= span.first && code <= span.last) {
            const bool upper = (code >= 0xC0 && code <= 0xDE) || (code >= 0x391 && code <= 0x3AB) ||
                               (code >= 0x400 && code <= 0x42F);
            return {length, upper};
        }
    }
    return {};
}

// What is not prose is covered with spaces, keeping the positions.
std::string masked(std::string_view line) {
    std::string out(line);
    const auto hide = [&](size_t from, size_t to) {
        std::fill(out.begin() + static_cast<std::ptrdiff_t>(from),
                  out.begin() + static_cast<std::ptrdiff_t>(std::min(to, out.size())), ' ');
    };
    for (size_t i = 0; i < out.size(); ++i) {
        const char c = out[i];
        size_t end = std::string::npos;
        if (c == '`' || c == '$') {
            size_t run = 1;
            while (i + run < out.size() && out[i + run] == c) {
                ++run;
            }
            const size_t close = out.find(std::string(run, c), i + run);
            end = close == std::string::npos ? (c == '`' ? out.size() : std::string::npos)
                                             : close + run;
        } else if (c == '<') {
            const size_t close = out.find('>', i + 1);
            end = close == std::string::npos ? std::string::npos : close + 1;
        } else if (c == ']' && i + 1 < out.size() && out[i + 1] == '(') {
            const size_t close = out.find(')', i + 2);
            end = close == std::string::npos ? out.size() : close + 1;
        } else if (c == '[' && i + 1 < out.size() && out[i + 1] == '^') {
            const size_t close = out.find(']', i + 2);
            end = close == std::string::npos ? std::string::npos : close + 1;
        }
        if (end != std::string::npos) {
            hide(i, end);
            i = end - 1;
        }
    }
    // URLs, e-mail addresses, paths and file names: the whole chunk.
    for (size_t from = 0; from < out.size();) {
        const size_t to = std::min(out.find_first_of(" \t", from), out.size());
        const std::string_view chunk = std::string_view(out).substr(from, to - from);
        bool address =
            chunk.find_first_of("@/\\_&#") != std::string_view::npos || chunk.starts_with("www.");
        for (size_t i = 1; !address && i + 1 < chunk.size(); ++i) {
            address = chunk[i] == '.' && letter_at(chunk, i + 1).length > 0 && chunk[i - 1] != '.';
        }
        if (address) {
            hide(from, to);
        }
        from = to + 1;
    }
    return out;
}

enum Script { kAny, kLatin, kCyrillic, kArabic, kDevanagari, kBengali, kOther };

// The alphabet of a word, from its first letter.
Script script_of(std::string_view word) {
    const auto lead = static_cast<unsigned char>(word.front());
    if (lead < 0xD0) {
        return lead >= 0xCE ? kOther : kLatin;  // Greek is separate
    }
    if (lead <= 0xD4) {
        return kCyrillic;
    }
    if (lead >= 0xD8 && lead <= 0xDB) {
        return kArabic;
    }
    if (lead == 0xE0 && word.size() > 1) {
        const auto next = static_cast<unsigned char>(word[1]);
        return next == 0xA4 || next == 0xA5   ? kDevanagari
               : next == 0xA6 || next == 0xA7 ? kBengali
                                              : kOther;
    }
    return lead == 0xE1 ? kLatin : kOther;
}

Script dictionary_script(std::string_view code) {
    for (const std::string_view latin : {"de", "en", "es", "fr", "id", "it", "pt"}) {
        if (code == latin) {
            return kLatin;
        }
    }
    return code == "ru"   ? kCyrillic
           : code == "ar" ? kArabic
           : code == "hi" ? kDevanagari
           : code == "bn" ? kBengali
                          : kAny;  // those added by the user
}

std::string plain(std::string_view word) {
    std::string out(word);
    for (size_t at = out.find(kApostrophe); at != std::string::npos; at = out.find(kApostrophe)) {
        out.replace(at, kApostrophe.size(), "'");
    }
    return out;
}

}  // namespace

std::vector<Range> prose_words(std::string_view line) {
    std::vector<Range> words;
    if (line.size() > kMaxLine) {
        return words;
    }
    // Indented code (a nested list is not).
    const size_t indent = line.find_first_not_of(' ');
    if ((line.starts_with('\t') || (indent != std::string_view::npos && indent >= 4)) &&
        std::string_view("-*+0123456789").find(line[line.find_first_not_of(" \t")]) ==
            std::string_view::npos) {
        return words;
    }
    const std::string text = masked(line);
    const std::string_view view = text;
    for (size_t i = 0; i < view.size();) {
        const auto is_digit = [&](size_t at) { return view[at] >= '0' && view[at] <= '9'; };
        if (letter_at(view, i).length == 0 && !is_digit(i)) {
            ++i;
            continue;
        }
        const size_t start = i;
        size_t letters = 0;
        bool skip = false;
        while (i < view.size()) {
            const Letter found = letter_at(view, i);
            if (found.length > 0) {
                skip = skip || (found.upper && i > start);  // acronyms and camelCase
                i += found.length;
                ++letters;
            } else if (is_digit(i)) {
                skip = true;
                ++i;
            } else {
                // An apostrophe continues the word only if a letter follows.
                const size_t mark = view[i] == '\''                           ? 1
                                    : view.substr(i).starts_with(kApostrophe) ? kApostrophe.size()
                                                                              : 0;
                if (mark == 0 || i + mark >= view.size() || letter_at(view, i + mark).length == 0) {
                    break;
                }
                i += mark;
            }
        }
        if (!skip && letters > 1 && i - start <= kMaxWord) {
            words.push_back({start, i});
        }
    }
    return words;
}

std::vector<Dictionary> find_dictionaries(const std::vector<std::filesystem::path>& folders) {
    namespace fs = std::filesystem;
    std::map<std::string, Dictionary> found;
    for (const fs::path& folder : folders) {
        std::error_code error;
        for (fs::directory_iterator it(folder, error), end; !error && it != end;
             it.increment(error)) {
            std::error_code ignored;
            for (fs::directory_iterator file(it->path(), ignored);
                 !ignored && file != fs::directory_iterator(); file.increment(ignored)) {
                fs::path dic = file->path();
                if (dic.extension() == ".aff" &&
                    fs::exists(dic.replace_extension(".dic"), ignored)) {
                    const std::string code = it->path().filename().string();
                    found[code] = {code, file->path(), dic};
                    break;
                }
            }
        }
    }
    std::vector<Dictionary> out;
    for (auto& [code, dictionary] : found) {
        out.push_back(std::move(dictionary));
    }
    return out;
}

SpellChecker::SpellChecker() = default;
SpellChecker::~SpellChecker() = default;
SpellChecker::SpellChecker(SpellChecker&&) noexcept = default;
SpellChecker& SpellChecker::operator=(SpellChecker&&) noexcept = default;

bool SpellChecker::load(const Dictionary& dictionary, const std::filesystem::path& personal) {
    dictionary_.reset();
    known_.clear();
    personal_ = personal;
    std::error_code error;
    if (!std::filesystem::exists(dictionary.aff, error) ||
        !std::filesystem::exists(dictionary.dic, error)) {
        return false;
    }
    dictionary_ = std::make_unique<Hunspell>(dictionary.aff.string().c_str(),
                                             dictionary.dic.string().c_str());
    const std::string& encoding = dictionary_->get_dict_encoding();
    latin1_ = encoding == "ISO8859-1";
    if (!latin1_ && encoding != "UTF-8") {
        dictionary_.reset();
        return false;
    }
    script_ = dictionary_script(dictionary.code);
    std::ifstream words(personal_);
    for (std::string word; std::getline(words, word);) {
        if (const auto ready = encoded(word); ready && !word.empty() && word.size() <= kMaxWord) {
            dictionary_->add(*ready);
        }
    }
    return true;
}

std::optional<std::string> SpellChecker::encoded(std::string_view word) const {
    std::string text = plain(word);
    if (!latin1_) {
        return text;
    }
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            out += text[i];
        } else if ((c == 0xC2 || c == 0xC3) && i + 1 < text.size()) {
            out += static_cast<char>(((c & 0x03U) << 6) |
                                     (static_cast<unsigned char>(text[++i]) & 0x3FU));
        } else {
            return std::nullopt;
        }
    }
    return out;
}

bool SpellChecker::correct(std::string_view word) {
    if (!dictionary_) {
        return true;
    }
    const std::string key(word);
    if (const auto found = known_.find(key); found != known_.end()) {
        return found->second;
    }
    // What does not fit the dictionary cannot be judged.
    const auto ready = encoded(word);
    const bool good = !ready || dictionary_->spell(*ready);
    known_.emplace(key, good);
    return good;
}

std::vector<Range> SpellChecker::misspelled(std::string_view line) {
    std::vector<Range> out;
    if (!dictionary_) {
        return out;
    }
    for (const Range& word : prose_words(line)) {
        const std::string_view text = line.substr(word.start, word.end - word.start);
        if ((script_ == kAny || script_of(text) == script_) && !correct(text)) {
            out.push_back(word);
        }
    }
    return out;
}

std::vector<std::string> SpellChecker::suggest(std::string_view word, size_t limit) {
    const auto ready = dictionary_ ? encoded(word) : std::nullopt;
    if (!ready) {
        return {};
    }
    std::vector<std::string> found = dictionary_->suggest(*ready);
    found.resize(std::min(found.size(), limit));
    if (latin1_) {
        for (std::string& suggestion : found) {
            std::string out;
            for (const char c : suggestion) {
                const auto byte = static_cast<unsigned char>(c);
                if (byte < 0x80) {
                    out += c;
                } else {
                    out += static_cast<char>(0xC0U | (byte >> 6));
                    out += static_cast<char>(0x80U | (byte & 0x3FU));
                }
            }
            suggestion = std::move(out);
        }
    }
    return found;
}

void SpellChecker::ignore(std::string_view word) {
    if (const auto ready = dictionary_ ? encoded(word) : std::nullopt) {
        dictionary_->add(*ready);
        known_.clear();
    }
}

bool SpellChecker::add(std::string_view word) {
    ignore(word);
    std::error_code error;
    std::filesystem::create_directories(personal_.parent_path(), error);
    std::ofstream words(personal_, std::ios::app);
    words << plain(word) << '\n';
    return static_cast<bool>(words.flush());
}

}  // namespace vellum::editor
