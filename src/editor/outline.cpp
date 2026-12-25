// SPDX-License-Identifier: MIT
#include "editor/outline.h"

namespace vellum::editor {

std::vector<Heading> outline(std::string_view text) {
    std::vector<Heading> found;
    char fence = 0;  // character that opened the code block
    size_t fence_length = 0;
    for (size_t start = 0; start < text.size();) {
        size_t end = text.find('\n', start);
        end = end == std::string_view::npos ? text.size() : end;
        std::string_view line = text.substr(start, end - start);
        const size_t offset = start;
        start = end + 1;

        size_t indent = 0;
        while (indent < line.size() && line[indent] == ' ') {
            ++indent;
        }
        if (indent > 3) {
            continue;  // indented code
        }
        line.remove_prefix(indent);
        if (line.empty()) {
            continue;
        }
        size_t run = 0;
        while (run < line.size() && line[run] == line[0]) {
            ++run;
        }
        if (fence != 0) {
            if (line[0] == fence && run >= fence_length) {
                fence = 0;
            }
            continue;
        }
        if ((line[0] == '`' || line[0] == '~') && run >= 3) {
            fence = line[0];
            fence_length = run;
            continue;
        }
        if (line[0] != '#' || run > 6 || (run < line.size() && line[run] != ' ')) {
            continue;
        }
        std::string_view title = line.substr(run);
        while (!title.empty() && title.front() == ' ') {
            title.remove_prefix(1);
        }
        while (!title.empty() && (title.back() == ' ' || title.back() == '\r')) {
            title.remove_suffix(1);
        }
        // Optional closing sequence: "## Title ##".
        const size_t last = title.find_last_not_of('#');
        if (last == std::string_view::npos) {
            title = {};
        } else if (last + 1 < title.size() && title[last] == ' ') {
            title = title.substr(0, last);
        }
        if (!title.empty()) {
            found.push_back({static_cast<unsigned>(run), std::string(title), offset});
        }
    }
    return found;
}

}  // namespace vellum::editor
