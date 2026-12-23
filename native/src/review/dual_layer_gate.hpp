#pragma once

#include "common/types.hpp"
#include "review/error.hpp"

#include <lapilli/ordered.hpp>

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains::authoring {
struct EditableDomainDef;
} // namespace anatomia::domains::authoring

namespace anatomia::review {

enum class DualLayerGateMode { Advisory, Enforced };

// Keep a potential block distinct from enforcement under the selected mode.
struct DualLayerGateResult {
    DualLayerGateMode mode = DualLayerGateMode::Advisory;
    bool pass = false;
    bool would_block = false;
    bool blocking = false;
};

// Changed anchors lacking classification or business ownership.
struct ProgramDomainGate : DualLayerGateResult {
    std::vector<std::string> unclassified_anchors;
    std::vector<std::string> business_unowned_anchors;
};

// Clause ownership, program refinement and dependency-only exemptions.
struct BusinessDomainGate : DualLayerGateResult {
    struct Clause {
        std::string id;
        std::string source_file;
        std::string heading;
    };
    bool skipped_for_dependency_only_change = false;
    std::vector<Clause> unowned_clauses;
    std::vector<Clause> program_unrefined_clauses;
};

// Independent program and business checks for the same revision.
struct DualLayerReview {
    ProgramDomainGate program;
    BusinessDomainGate business;
};

// All inputs are borrowed from the caller until the review returns.
struct DualLayerInputView {
    std::string_view repo_path;
    std::string_view source_revision;
    std::span<const FunctionNode> functions;
    const lapilli::OrderedSet<std::string>& changed_anchors;
    const lapilli::OrderedSet<std::string>& business_owned_anchors;
    std::span<const std::string> changed_paths;
    std::span<const SpecClause> spec_clauses;
    std::span<const domains::authoring::EditableDomainDef> business_domains;
    DualLayerGateMode mode;
};

// Evaluate both ownership policies over the supplied change evidence.
[[nodiscard]] ReviewResult<DualLayerReview> build_dual_layer_review(
    const DualLayerInputView& input);

} // namespace anatomia::review
