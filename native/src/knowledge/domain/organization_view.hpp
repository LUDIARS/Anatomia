// Domain: domain-modeling
#pragma once

#include "common/types.hpp"
#include "knowledge/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::knowledge {

// Identity and location used to report analyzed symbols lacking ownership.
struct AnalyzedCodeSymbol {
    std::string id;
    std::string anchor_id;
    std::string qualified_name;
    std::string source_path;
    SourceLines source_range;
};

// Summarize approved hierarchy, implementation coverage and remaining drift.
struct DomainOrganizationView {
    struct Domain {
        enum class ImplementationStatus { Implemented, Missing };
        std::string id;
        std::string name;
        std::string purpose;
        bool assignable = false;
        std::optional<std::string> parent_id;
        std::vector<std::string> child_ids;
        std::vector<std::string> owned_clause_ids;
        std::vector<std::string> owned_code_symbol_ids;
        ImplementationStatus implementation_status = ImplementationStatus::Missing;
    };
    struct TypedEdge {
        std::string id;
        std::string kind;
        std::string from;
        std::string to;
        std::optional<Json> evidence;
    };
    struct UnassignedSymbol {
        std::string id;
        std::optional<std::string> anchor_id;
        std::string qualified_name;
        std::string source_path;
        std::optional<SourceLines> source_range;
    };
    struct Finding {
        enum class Kind { SpecOnly, CodeOnly };
        enum class Disposition { None, GateA, GateB };
        Kind kind{};
        std::string entity_id;
        Disposition disposition{};
    };
    std::optional<std::string> knowledge_head;
    std::vector<Domain> domains;
    std::vector<TypedEdge> typed_edges;
    std::vector<UnassignedSymbol> unassigned_code_symbols;
    std::vector<Finding> drift_findings;
};

// Join the graph with current code symbols to surface missing links.
[[nodiscard]] DomainOrganizationView build_domain_organization_view(
    const KnowledgeGraph& state, std::span<const AnalyzedCodeSymbol> analyzed_code_symbols =
                                     std::span<const AnalyzedCodeSymbol>{});

} // namespace anatomia::knowledge
