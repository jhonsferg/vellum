// SPDX-License-Identifier: MIT
#pragma once

/** @file
 *  @brief Scripted input for tests. */

#include <deque>
#include <functional>
#include <string>

namespace vellum::app {

/// @brief Test script (only with VELLUM_ENABLE_SCRIPTING): injects real SDL
/// events and asks for screenshots.
///
/// One command per line:
///
/// @code
///     key [ctrl+][shift+]<key>   type <text>   wheel <ticks>
///     move x y   click x y   drag x1 y1 x2 y2   shot <path.png>
///     echo-clipboard   quit
/// @endcode
///
/// The other commands (`shot <path>`, `resize w h`, `minimize`, `restore`,
/// `bench <frames>`, `stats`) are run by the application.
class Script {
   public:
    explicit Script(const std::string& path);  ///< Loads the script from a file.

    /// @brief Whether commands remain.
    [[nodiscard]] bool active() const { return !lines_.empty(); }
    /// @brief Runs the next command; those that depend on the application go to `app`.
    void step(const std::function<void(const std::string&, const std::string&)>& app);

   private:
    std::deque<std::string> lines_;
    std::deque<std::string> texts_;  // SDL does not copy the text of TEXT_INPUT
    std::string saved_clipboard_;
};

}  // namespace vellum::app
