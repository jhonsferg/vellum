// SPDX-License-Identifier: MIT
#pragma once

/**
 * @file
 * @brief C++ side of the C/C++ boundary of vellum.
 *
 * This is the ONLY entry point the C++ code of the application uses to reach
 * mdcore; it never includes the headers of vellum/mdcore/ directly. That keeps
 * the translation from "C API with opaque pointers" to idiomatic C++ RAII in a
 * single place that can be audited.
 */

extern "C" {
#include "vellum/mdcore/document.h"
#include "vellum/mdcore/node.h"
#include "vellum/mdcore/types.h"
}

#include <cstddef>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace vellum::mdcore {

/// @brief Light, non-owning view of a VmdNode.
///
/// Valid only while the Document that owns the tree is alive (the same rule as
/// VmdStringView in C).
class NodeView {
   public:
    /// @brief Wraps a node of a live document.
    explicit NodeView(const VmdNode* node) : node_(node) {}

    /// @brief Type of the node.
    [[nodiscard]] VmdNodeType type() const { return vmd_node_type(node_); }

    /// @brief Text of the node; empty for structural nodes.
    [[nodiscard]] std::string_view text() const {
        const VmdStringView view = vmd_node_text(node_);
        return {view.data, view.length};
    }

    /// @brief Generic numeric attribute (heading level, cell alignment...).
    /// @see vmd_node_detail()
    [[nodiscard]] unsigned detail() const { return vmd_node_detail(node_); }

    /// @brief VMD_FLAG_* bits.
    [[nodiscard]] unsigned flags() const { return vmd_node_flags(node_); }

    /// @brief Whether `predicate` holds for any direct child. Unlike children(),
    /// it does not allocate.
    template <typename F>
    [[nodiscard]] bool any_child(F&& predicate) const {
        for (const VmdNode* child = vmd_node_first_child(node_); child != nullptr;
             child = vmd_node_next_sibling(child)) {
            if (predicate(NodeView(child))) {
                return true;
            }
        }
        return false;
    }

    /// @brief Direct children of this node, in order.
    ///
    /// Returned as a vector for simplicity. If iteration speed ever matters it can
    /// become a lazy iterator without changing the public API of NodeView.
    [[nodiscard]] std::vector<NodeView> children() const {
        std::vector<NodeView> result;
        for (const VmdNode* child = vmd_node_first_child(node_); child != nullptr;
             child = vmd_node_next_sibling(child)) {
            result.emplace_back(child);
        }
        return result;
    }

   private:
    const VmdNode* node_;
};

/// @brief A parsed Markdown document that owns its C VmdDocument.
///
/// Move-only: it holds a C resource that has no defined copy semantics.
class Document {
   public:
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;
    Document(Document&&) noexcept = default;  ///< Moves ownership of the parsed document.
    /// @brief Moves ownership of the parsed document.
    Document& operator=(Document&&) noexcept = default;
    ~Document() = default;

    /// @brief Parses `text`.
    /// @return The document, or std::nullopt if vmd_parse() fails.
    static std::optional<Document> parse(std::string_view text) {
        VmdDocument* raw = vmd_parse(text.data(), text.size());
        if (raw == nullptr) {
            return std::nullopt;
        }
        return Document(raw);
    }

    /// @brief Root node of the syntax tree.
    [[nodiscard]] NodeView root() const { return NodeView(vmd_document_root(handle_.get())); }

   private:
    struct DocumentDeleter {
        void operator()(VmdDocument* doc) const noexcept { vmd_document_free(doc); }
    };

    explicit Document(VmdDocument* raw) : handle_(raw) {}

    std::unique_ptr<VmdDocument, DocumentDeleter> handle_;
};

}  // namespace vellum::mdcore
