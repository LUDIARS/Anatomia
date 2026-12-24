// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

namespace anatomia::modules {
enum class ModuleGranularity;
} // namespace anatomia::modules

namespace anatomia::domains::discovery {

// Select the minimum proposal size and the module boundary used for grouping.
struct OrphanInvestigationOptions {
    // Keep fractions and negative values until the positive-integer check at the boundary.
    std::optional<double> min_group_functions;
    std::optional<modules::ModuleGranularity> granularity;
};

// Record stable identity and position for one unassigned function.
struct OrphanFunctionLocation {
    static constexpr std::string_view kReason = "unassigned-domain";
    AnchorId anchor;
    std::string name;
    std::string signature;
    std::string signature_shape;
    std::optional<std::string> enclosing_type;
    std::string file;
    // One-based inclusive lines for evidence exported to the workflow and web layers.
    std::size_t line = 0;
    std::size_t end_line = 0;
};

// Combine sorted function evidence and cohesion for one existing module.
struct OrphanFeatureGroup {
    std::string group_id;
    std::string module_id;
    std::string kind;
    std::string label;
    std::size_t size = 0;
    std::size_t function_count = 0;
    double cohesion = 0;
    std::vector<OrphanFunctionLocation> functions;
};

// Partition unassigned functions into candidate groups and remaining evidence.
struct OrphanInvestigation {
    std::string snapshot_id;
    std::vector<OrphanFunctionLocation> functions;
    std::vector<OrphanFeatureGroup> groups;
    std::vector<OrphanFeatureGroup> candidate_groups;
    std::vector<OrphanFunctionLocation> remaining_functions;
    double min_group_functions = 3;
    modules::ModuleGranularity granularity;
};

enum class DiscoveryError : std::uint8_t {
    InvalidMinimum,
    MissingIdentity,
    ModuleEvaluation,
    DigestFailed
};

// Carry the validation failure or underlying graph diagnostic with its category.
struct DiscoveryDiagnostic {
    DiscoveryError code;
    std::string message;
};

// Return the stable category label independent of the input-specific message.
[[nodiscard]] std::string_view to_string(DiscoveryError code) noexcept;

// Omitted options select groups of at least three functions and directory granularity.
[[nodiscard]] Expected<OrphanInvestigation, DiscoveryDiagnostic> investigate_orphan_functions(
    const core::AnalysisContext& context,
    const OrphanInvestigationOptions& options = OrphanInvestigationOptions{});

} // namespace anatomia::domains::discovery
