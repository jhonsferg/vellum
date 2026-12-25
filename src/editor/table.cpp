// SPDX-License-Identifier: MIT
#include "editor/table.h"

#include <algorithm>
#include <string>
#include <vector>

#include "editor/text_ops.h"
#include "editor/utf8.h"

namespace vellum::editor {

namespace {

constexpr size_t kMaxRows = 2000;
constexpr size_t kMaxColumns = 64;

enum class Align { None, Left, Center, Right };

struct Table {
    size_t from = 0;
    size_t to = 0;
    std::string prefix;                          // indentation or quote markers
    std::vector<std::vector<std::string>> rows;  // without the separator row
    std::vector<Align> align;
    size_t row = 0;  // where the cursor is
    size_t column = 0;
};

std::string_view line_at(std::string_view text, size_t start) {
    return text.substr(start, line_end(text, start) - start);
}

size_t prefix_length(std::string_view line) {
    const size_t at = line.find_first_not_of(" \t>");
    return at == std::string_view::npos ? line.size() : at;
}

bool has_pipe(std::string_view line) {
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '\\') {
            ++i;
        } else if (line[i] == '|') {
            return true;
        }
    }
    return false;
}

std::string trimmed(std::string_view cell) {
    const size_t first = cell.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    return std::string(cell.substr(first, cell.find_last_not_of(" \t") - first + 1));
}

// Cells of a row. `cursor` is a position inside the line; `column` receives the
// cell it falls in.
std::vector<std::string> cells(std::string_view line, size_t cursor, size_t* column) {
    size_t start = prefix_length(line);
    if (start < line.size() && line[start] == '|') {
        ++start;
    }
    std::vector<std::string> out;
    size_t at = start;
    size_t found = 0;
    for (size_t i = start; i <= line.size(); ++i) {
        if (i < line.size() && line[i] == '\\') {
            ++i;
            continue;
        }
        if (i >= line.size() || line[i] == '|') {
            const size_t end = std::min(i, line.size());
            // There is no cell after the last pipe.
            if (i < line.size() || !trimmed(line.substr(at, end - at)).empty()) {
                if (cursor >= at) {
                    found = out.size();
                }
                out.push_back(trimmed(line.substr(at, end - at)));
            }
            at = i + 1;
        }
    }
    if (column != nullptr) {
        *column = found;
    }
    return out;
}

std::optional<std::vector<Align>> separator(std::string_view line) {
    const std::vector<std::string> parts = cells(line, 0, nullptr);
    if (parts.empty() || !has_pipe(line)) {
        return std::nullopt;
    }
    std::vector<Align> out;
    for (const std::string& part : parts) {
        const bool left = part.starts_with(':');
        const bool right = part.size() > 1 && part.ends_with(':');
        const size_t dashes = static_cast<size_t>(std::ranges::count(part, '-'));
        if (dashes == 0 || dashes + (left ? 1 : 0) + (right ? 1 : 0) != part.size()) {
            return std::nullopt;
        }
        out.push_back(left && right ? Align::Center
                      : left        ? Align::Left
                      : right       ? Align::Right
                                    : Align::None);
    }
    return out;
}

bool inside_fence(std::string_view text, size_t pos) {
    bool inside = false;
    for (size_t at = 0; at < pos;) {
        const std::string_view line = line_at(text, at);
        const std::string_view body = line.substr(prefix_length(line));
        if (body.starts_with("```") || body.starts_with("~~~")) {
            inside = !inside;
        }
        at += line.size() + 1;
    }
    return inside;
}

std::optional<Table> parse(std::string_view text, size_t pos) {
    pos = std::min(pos, text.size());
    const size_t here = line_start(text, pos);
    if (!has_pipe(line_at(text, here))) {
        return std::nullopt;
    }
    size_t first = here;
    for (size_t n = 0; first > 0 && n < kMaxRows; ++n) {
        const size_t previous = line_start(text, first - 1);
        if (!has_pipe(line_at(text, previous))) {
            break;
        }
        first = previous;
    }
    Table table;
    table.from = first;
    size_t index = 0;
    for (size_t at = first; index < kMaxRows; ++index) {
        const std::string_view line = line_at(text, at);
        if (!has_pipe(line)) {
            break;
        }
        if (index == 1) {
            auto align = separator(line);
            if (!align) {
                return std::nullopt;
            }
            table.align = std::move(*align);
            if (at == here) {
                table.row = 0;
                (void)cells(line, pos - at, &table.column);
            }
        } else {
            size_t column = 0;
            table.rows.push_back(cells(line, at == here ? pos - at : 0, &column));
            if (at == here) {
                table.row = table.rows.size() - 1;
                table.column = column;
            }
        }
        if (index == 0) {
            table.prefix = std::string(line.substr(0, prefix_length(line)));
        }
        table.to = at + line.size();
        if (table.to >= text.size()) {
            ++index;
            break;
        }
        at = table.to + 1;
    }
    if (index < 2 || inside_fence(text, first)) {
        return std::nullopt;
    }
    size_t columns = table.align.size();
    for (const auto& row : table.rows) {
        columns = std::max(columns, row.size());
    }
    if (columns == 0 || columns > kMaxColumns) {
        return std::nullopt;
    }
    table.align.resize(columns, Align::None);
    for (auto& row : table.rows) {
        row.resize(columns);
    }
    table.column = std::min(table.column, columns - 1);
    return table;
}

// Width in columns of a monospaced font (CJK and emoji take two).
size_t width_of(std::string_view cell) {
    size_t width = 0;
    for (size_t i = 0; i < cell.size();) {
        const auto lead = static_cast<unsigned char>(cell[i]);
        const size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        const bool wide = length == 4 || (length == 3 && lead >= 0xE3 && lead <= 0xED);
        width += wide ? 2 : 1;
        i += length;
    }
    return width;
}

struct Written {
    std::string text;
    // Where the content of the requested cell ends up, inside `text`.
    size_t cell_from = 0;
    size_t cell_to = 0;
};

Written write(const Table& table, size_t row, size_t column) {
    const size_t columns = table.align.size();
    std::vector<size_t> widths(columns, 3);
    for (const auto& cells_of : table.rows) {
        for (size_t c = 0; c < columns; ++c) {
            widths[c] = std::max(widths[c], width_of(cells_of[c]));
        }
    }
    Written out;
    for (size_t r = 0; r < table.rows.size(); ++r) {
        if (r > 0) {
            out.text += '\n';
        }
        out.text += table.prefix + "|";
        for (size_t c = 0; c < columns; ++c) {
            const std::string& cell = table.rows[r][c];
            const size_t pad = widths[c] - width_of(cell);
            const size_t before = table.align[c] == Align::Right    ? pad
                                  : table.align[c] == Align::Center ? pad / 2
                                                                    : 0;
            out.text += std::string(before + 1, ' ');
            if (r == row && c == column) {
                out.cell_from = out.text.size();
                out.cell_to = out.cell_from + cell.size();
            }
            out.text += cell + std::string(pad - before + 1, ' ') + "|";
        }
        if (r == 0) {
            out.text += '\n' + table.prefix + "|";
            for (size_t c = 0; c < columns; ++c) {
                const bool left = table.align[c] == Align::Left || table.align[c] == Align::Center;
                const bool right =
                    table.align[c] == Align::Right || table.align[c] == Align::Center;
                out.text += std::string(left ? ":" : "-") + std::string(widths[c], '-') +
                            (right ? ":" : "-") + "|";
            }
        }
    }
    return out;
}

}  // namespace

bool in_table(std::string_view text, size_t pos) { return parse(text, pos).has_value(); }

std::optional<FormatEdit> table_edit(std::string_view text, size_t pos, TableOp op) {
    std::optional<Table> parsed = parse(text, pos);
    if (!parsed) {
        return std::nullopt;
    }
    Table& table = *parsed;
    const size_t columns = table.align.size();
    size_t row = table.row;
    size_t column = table.column;
    const std::vector<std::string> blank(columns);
    switch (op) {
        case TableOp::Format:
            break;
        case TableOp::NextCell:
            if (++column >= columns) {
                column = 0;
                if (++row >= table.rows.size()) {
                    table.rows.push_back(blank);
                }
            }
            break;
        case TableOp::PreviousCell:
            if (column > 0) {
                --column;
            } else if (row > 0) {
                --row;
                column = columns - 1;
            }
            break;
        case TableOp::RowBelow:
            ++row;
            table.rows.insert(table.rows.begin() + static_cast<std::ptrdiff_t>(row), blank);
            break;
        case TableOp::DeleteRow:
            // The header cannot be removed.
            if (row > 0) {
                table.rows.erase(table.rows.begin() + static_cast<std::ptrdiff_t>(row));
                row = std::min(row, table.rows.size() - 1);
            }
            break;
        case TableOp::ColumnRight:
            if (columns < kMaxColumns) {
                ++column;
                const auto at = static_cast<std::ptrdiff_t>(column);
                table.align.insert(table.align.begin() + at, Align::None);
                for (auto& cells_of : table.rows) {
                    cells_of.insert(cells_of.begin() + at, std::string());
                }
            }
            break;
        case TableOp::DeleteColumn:
            if (columns > 1) {
                const auto at = static_cast<std::ptrdiff_t>(column);
                table.align.erase(table.align.begin() + at);
                for (auto& cells_of : table.rows) {
                    cells_of.erase(cells_of.begin() + at);
                }
                column = std::min(column, table.align.size() - 1);
            }
            break;
        case TableOp::AlignLeft:
            table.align[column] = Align::Left;
            break;
        case TableOp::AlignCenter:
            table.align[column] = Align::Center;
            break;
        case TableOp::AlignRight:
            table.align[column] = Align::Right;
            break;
    }
    Written written = write(table, row, column);
    const bool moving = op == TableOp::NextCell || op == TableOp::PreviousCell;
    const size_t cursor = table.from + written.cell_to;
    // When jumping to a cell its content is selected, ready to be overwritten.
    const size_t anchor = moving ? table.from + written.cell_from : cursor;
    return FormatEdit{table.from, table.to, std::move(written.text), anchor, cursor};
}

}  // namespace vellum::editor
