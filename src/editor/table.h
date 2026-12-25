// SPDX-License-Identifier: MIT
/** @file
 *  @brief Editing of Markdown tables as text: move between cells, add, remove and
 *  align, always leaving the table tidy. */
#pragma once

#include <optional>
#include <string_view>

#include "editor/format.h"

namespace vellum::editor {

/// @brief Table operation.
enum class TableOp {
    Format,
    NextCell,  // at the end it adds a row
    PreviousCell,
    RowBelow,
    DeleteRow,
    ColumnRight,
    DeleteColumn,
    AlignLeft,
    AlignCenter,
    AlignRight,
};

/// @brief Whether the position is inside a table.
[[nodiscard]] bool in_table(std::string_view text, size_t pos);

/// @brief Applies a table operation. nullopt if the cursor is not in a table.
[[nodiscard]] std::optional<FormatEdit> table_edit(std::string_view text, size_t pos, TableOp op);

}  // namespace vellum::editor
