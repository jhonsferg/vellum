// SPDX-License-Identifier: MIT
/** @file
 *  @brief Spell checker over Hunspell that skips what is not prose in Markdown. */
#pragma once

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "editor/search.h"

class Hunspell;

namespace vellum::editor {

/// @brief Words of a line worth checking. Code, addresses, tags, formulas,
/// acronyms and anything containing digits are left out.
[[nodiscard]] std::vector<Range> prose_words(std::string_view line);

/// @brief A dictionary found on disk.
struct Dictionary {
    std::string code;           ///< name of its folder: "es", "en"…
    std::filesystem::path aff;  ///< Path of the affix file.
    std::filesystem::path dic;  ///< Path of the word list.
};

/// @brief One dictionary per subfolder (with an .aff and its .dic). Later
/// folders take precedence over earlier ones.
[[nodiscard]] std::vector<Dictionary> find_dictionaries(
    const std::vector<std::filesystem::path>& folders);

/// @brief Spell checker backed by Hunspell.
class SpellChecker {
   public:
    SpellChecker();
    ~SpellChecker();
    SpellChecker(SpellChecker&&) noexcept;             ///< Moves the loaded dictionary.
    SpellChecker& operator=(SpellChecker&&) noexcept;  ///< Moves the loaded dictionary.

    /// @brief Without a dictionary (or with an unsupported encoding) the checker
    /// stays off.
    bool load(const Dictionary& dictionary, const std::filesystem::path& personal);
    /// @brief Whether a dictionary is loaded.
    [[nodiscard]] bool active() const { return dictionary_ != nullptr; }

    [[nodiscard]] bool correct(std::string_view word);  ///< Whether the word is spelled correctly.
    /// @brief Misspelled words of a line.
    [[nodiscard]] std::vector<Range> misspelled(std::string_view line);
    /// @brief Suggested replacements, in UTF-8.
    [[nodiscard]] std::vector<std::string> suggest(std::string_view word, size_t limit = 5);
    void ignore(std::string_view word);  ///< Accepts the word until the program closes.
    /// @brief Adds the word to the personal dictionary; false on failure.
    bool add(std::string_view word);

   private:
    /// @brief Converts to the dictionary encoding; empty if the word does not fit.
    [[nodiscard]] std::optional<std::string> encoded(std::string_view word) const;
    bool latin1_ = false;
    // Alphabet of the dictionary (0: any). Words in another one are not judged.
    int script_ = 0;
    std::unique_ptr<Hunspell> dictionary_;
    std::filesystem::path personal_;
    std::unordered_map<std::string, bool> known_;
};

}  // namespace vellum::editor
