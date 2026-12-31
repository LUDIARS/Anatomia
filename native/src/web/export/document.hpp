#pragma once

#include "web/export/vis_data.hpp"

namespace anatomia::web::detail {
// Assemble the static document with the same HTML and script escaping as the web adapter.
[[nodiscard]] std::string render_document(std::string_view title, const Json& view);
// Preserve the insertion order of the browser's JSON properties.
[[nodiscard]] Json graph_payload(const VisData& view);
// The wire form of one node and of one edge, as the prepared graph slices store them.
[[nodiscard]] Json node_json(const VisNode& node);
[[nodiscard]] Json edge_json(const VisEdge& edge);
// Map the unresolved call reason to the public graph spelling.
[[nodiscard]] std::string reason_name(UnresolvedReason reason);
// Map graph edge categories to the exported legend names.
[[nodiscard]] std::string edge_name(EdgeKind kind);
} // namespace anatomia::web::detail
