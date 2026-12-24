// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "providers/types.hpp"
#include "supply/error.hpp"
#include "supply/metrics.hpp"
#include "supply/thresholds.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::supply {

// Changed functions and graph context shared across the verification gates.
struct DiffInput {
    struct DomainCardText {
        std::string domain;
        std::string text;
    };

    std::vector<FunctionNode> changed;
    // Borrowed from the caller for the whole gate run, including all graph queries.
    const graph::CodeGraphQuery& graph;
    const graph::CodeGraphQuery* base_graph = nullptr;
    std::optional<std::vector<Rule>> rules;
    std::optional<DomainMembership> membership;
    std::optional<std::vector<DomainCardText>> domain_cards;
    std::optional<std::vector<SpecClause>> spec_clauses;
    std::optional<std::vector<Link>> links;
    std::optional<Thresholds> thresholds;
    std::optional<std::vector<FunctionNode>> siblings;
};

// Named check with its severity and evaluation callback.
struct Gate {
    GateResult::Gate name;
    RuleSeverity severity;
    std::function<SupplyResult<GateResult>(const DiffInput&)> run;
};

// Vector source and optional cutoff for semantic similarity.
struct DuplicationDeps {
    providers::EmbeddingClient embed;
    std::optional<double> similarity_threshold;
};

// Extract the identities of the changed functions.
[[nodiscard]] std::vector<AnchorId> changed_anchors(const DiffInput& input);
// Recognize test paths excluded from production-only checks.
[[nodiscard]] bool is_test_file_path(std::string_view file_path);
// Select changed functions outside test files.
[[nodiscard]] std::vector<FunctionNode> production_changed(const DiffInput& input);

} // namespace anatomia::supply
