#pragma once

#include "graph/symbol_lookup.hpp"
#include "project/manager.hpp"

namespace anatomia::project::detail {

enum class Lookup { Find, Callers, Callees };
using Hits = std::vector<graph::SymbolHit>;

// Use the same lookup and ordered JSON projections at both adapter boundaries.
[[nodiscard]] std::optional<graph::SymbolLookupOptions::Mode> match_mode(std::string_view mode);
// Look up a name or adjacent definitions in a single immutable context.
[[nodiscard]] Expected<Hits, graph::GraphError> lookup(const core::AnalysisContext& context,
                                                       Lookup operation, std::string_view symbol,
                                                       graph::SymbolLookupOptions options);
// Preserve the Node SymbolHit key order, including a null anchor.
[[nodiscard]] Json hits_json(const Hits& hits);
// Project records created in memory use the registration key order.
[[nodiscard]] Json project_json(const Project& project);
// Append { source, dirs? } to a report, dropping the directories that the status does not name.
[[nodiscard]] Json spec_config_json(const SpecConfigStatus& status, Json report = Json::object());
// Loaded projects append new optional properties after the existing keys.
struct RegistryOrder {
    // Retain the field order before the first patch to a loaded record.
    static void restore(ProjectRegistry& registry, const Json& projects);
    // Serialize the current values using that order and any appended keys.
    [[nodiscard]] static Json encode(const ProjectRegistry& registry, const Project& project);
};
// Use the same registry snapshot and nullable selection as projects.list.
[[nodiscard]] Json list_json(ProjectManager& manager);

} // namespace anatomia::project::detail
