// Domain: supply-verify
#pragma once

#include "common/types.hpp"
#include "supply/error.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::supply {

// Relevant evidence collected for the task's landing anchors.
struct BundleInputs {
    std::vector<AnchorId> landing_anchors;
    std::vector<Rule> rules;
    std::vector<SpecClause> spec_clauses;
    std::vector<FunctionNode> exemplars;
    std::vector<AnchorId> impact_radius;
    std::vector<std::string> existing_domains;
    std::optional<std::vector<NearestEntry>> nearest_entries;
};

// Assembled context and the key used to cache it.
struct AddressedBundle {
    ContextBundle bundle;
    std::string content_key;
};

// One prompt section with its kind and immutability marker.
struct BundleSegment {
    enum class Kind { Domains, Rules, Spec, Exemplars, Impact, Entries, Landing };
    Kind kind;
    bool immutable;
    std::string text;
};

// Derive the content address from the selected landing anchors.
[[nodiscard]] SupplyResult<std::string> bundle_content_key(
    std::span<const AnchorId> landing_anchors);
// Assemble the supplied evidence and calculate its address.
[[nodiscard]] SupplyResult<AddressedBundle> assemble_bundle(const BundleInputs& inputs);
// Arrange prompt sections for reuse of the stable prefix.
[[nodiscard]] std::vector<BundleSegment> order_bundle_segments(const ContextBundle& bundle);

} // namespace anatomia::supply
