// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/engine.hpp"
#include "domains/core/error.hpp"
#include "domains/core/ontology.hpp"
#include "domains/core/predicate.hpp"

#include <optional>
#include <span>
#include <string>
#include <variant>
#include <vector>

namespace anatomia::domains {

// Preserve missing role and description on legacy results.
struct DetectionResult {
    std::string domain;
    std::optional<DomainRole> role;
    std::optional<std::string> description;
    std::vector<AnchorId> implementors;
    std::vector<Violation> violations;
    bool conforms = false;
};

// The analysis context exposes semantic ownership separately from policy evaluation.
struct DetectionPartition {
    std::vector<DetectionResult> domains;
    std::vector<DetectionResult> policy_results;
};

// Combine membership, preset matches and positive template matches in discovery order.
[[nodiscard]] Expected<DetectionResult, DomainDiagnostic> detect_domain(
    const DomainDef& definition, const graph::CodeGraphQuery& graph,
    std::span<const FunctionNode> functions, const FilterContext& context = FilterContext{});

// Evaluate both semantic and policy definitions in ontology order.
[[nodiscard]] Expected<std::vector<DetectionResult>, DomainDiagnostic> detect_domains(
    const DomainOntology& ontology, const graph::CodeGraphQuery& graph,
    std::span<const FunctionNode> functions, const FilterContext& context = FilterContext{});

// Split the two roles without changing relative order.
[[nodiscard]] DetectionPartition partition_detection_results(
    std::span<const DetectionResult> results);

// Legacy results without an explicit role denote semantic owners.
[[nodiscard]] bool is_semantic_detection_result(const DetectionResult& result) noexcept;

// Return only results eligible to own code, cards or scenes.
[[nodiscard]] std::vector<DetectionResult> semantic_detection_results(
    std::span<const DetectionResult> results);

// Reject policy-only results before materializing ownership.
[[nodiscard]] Expected<std::monostate, DomainDiagnostic> assert_semantic_detection_result(
    const DetectionResult& result);

} // namespace anatomia::domains
