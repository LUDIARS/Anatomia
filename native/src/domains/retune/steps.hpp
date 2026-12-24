// Domain: domain-modeling
#pragma once

#include "domains/retune/error.hpp"
#include "domains/retune/llm.hpp"
#include "domains/retune/prompts.hpp"
#include "domains/retune/types.hpp"

#include <lapilli/ordered.hpp>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains::retune {

// A directory ownership proposal with its confidence score.
struct Assignment {
    std::string dir;
    std::string domain;
    std::string module;
    double confidence = 0.5;
};

// A proposed module for directories still lacking an assignment.
struct LeftoverGroup {
    std::string domain;
    std::string module;
    std::string description;
    std::vector<std::string> dirs;
};

// Keep the first domain proposal and its report entry together.
struct DomainStep {
    std::vector<DomainSkeleton> skeleton;
    StepLog log;
};

// Record proposed directory owners before applying confidence checks.
struct AssignmentStep {
    std::vector<Assignment> assignments;
    StepLog log;
};

// Separate unresolved directories and low-confidence notes from the initial taxonomy.
struct Assembly {
    Taxonomy taxonomy;
    std::vector<DirStat> leftovers;
    std::vector<std::string> low_confidence;
};

// Record the remaining groups and whether the step needed a completion.
struct GroupStep {
    std::vector<LeftoverGroup> groups;
    StepLog log;
};

// Defaults come from RETUNE_MAX_MODULES_PER_DOMAIN and RETUNE_MIN_NODES_PER_MODULE.
[[nodiscard]] double max_modules_per_domain();
// Return the size below which a module becomes a merge candidate.
[[nodiscard]] double min_nodes_per_module();

// Build a domain skeleton from the project evidence.
[[nodiscard]] Expected<DomainStep, RetuneDiagnostic> step1_domains(
    const LLMClient& llm, std::string_view project, std::string_view purpose,
    std::span<const std::string> spec_headings, std::span<const DirStat> dirs,
    std::span<const std::string> screens = std::span<const std::string>{});
// Propose module owners for directories containing large functions.
[[nodiscard]] Expected<AssignmentStep, RetuneDiagnostic> step2_assign(
    const LLMClient& llm, std::span<const DomainSkeleton> skeleton, std::span<const DirStat> dirs);
// Create modules for usable assignments and retain unresolved directories.
[[nodiscard]] Assembly assemble_from_assignments(std::string_view project,
                                                 std::span<const DomainSkeleton> skeleton,
                                                 std::span<const Assignment> assignments,
                                                 std::span<const DirStat> dirs);
// Request new groups only when leftover directories exist.
[[nodiscard]] Expected<GroupStep, RetuneDiagnostic> step3_group(
    const LLMClient& llm, std::span<const DomainSkeleton> skeleton,
    std::span<const DirStat> leftovers);
// Attach the proposed paths and return the covered directories in insertion order.
[[nodiscard]] lapilli::OrderedSet<std::string> apply_groups(Taxonomy& taxonomy,
                                                            std::span<const LeftoverGroup> groups);
// Partition oversized domains in place using optional review evidence.
[[nodiscard]] Expected<StepLog, RetuneDiagnostic> step5_split(
    const LLMClient& llm, Taxonomy& taxonomy, double max_modules = max_modules_per_domain(),
    const DomainReviewSummary* review = nullptr);
// Combine small modules in place after counting the nodes owned by each.
[[nodiscard]] Expected<StepLog, RetuneDiagnostic> step6_merge(
    const LLMClient& llm, Taxonomy& taxonomy, std::span<const NodeSummary> nodes,
    double min_nodes = min_nodes_per_module(), const DomainReviewSummary* review = nullptr);

} // namespace anatomia::domains::retune
