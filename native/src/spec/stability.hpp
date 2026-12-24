// Domain: spec-linkage
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "spec/error.hpp"

#include <lapilli/ordered.hpp>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::spec {

// JS numeric state from the local v1 artifact.
struct LinkStabilityEntry {
    double streak = 0;
    double last_confidence = 0;
    std::string last_fingerprint;
};

using LinkStabilityState = lapilli::OrderedMap<std::string, LinkStabilityEntry>;

// A stable heuristic pair still needs an explicit decision before ratification.
struct PromotionCandidate {
    Link link;
    double streak = 0;
};

// Resolve the per-checkout stability artifact.
[[nodiscard]] std::string link_stability_path(std::string_view repo_root);

// Validate ANATOMIA_LINK_PROMOTE_STREAK as a positive JS integer.
[[nodiscard]] Expected<double, SpecDiagnostic> promote_streak_threshold() noexcept;

// Fold one distinct fingerprint into the non-explicit pairs that survived.
[[nodiscard]] LinkStabilityState update_stability(const LinkStabilityState& state,
                                                  std::span<const Link> links,
                                                  std::string_view fingerprint);

// An omitted threshold uses the environment, preserving configuration errors.
[[nodiscard]] Expected<std::vector<PromotionCandidate>, SpecDiagnostic> promotion_candidates(
    const LinkStabilityState& state, std::span<const Link> links,
    std::optional<double> threshold = std::nullopt);

// Missing state starts empty. Reject a malformed or unknown version.
[[nodiscard]] Expected<LinkStabilityState, SpecDiagnostic> load_stability(
    std::string_view repo_root) noexcept;

// Persist the local observations and return the written path.
[[nodiscard]] Expected<std::string, SpecDiagnostic> save_stability(std::string_view repo_root,
                                                                   const LinkStabilityState& state);

// Load, fold, save and return the new state without a second read.
[[nodiscard]] Expected<LinkStabilityState, SpecDiagnostic> record_analysis(
    std::string_view repo_root, std::span<const Link> links, std::string_view fingerprint);

} // namespace anatomia::spec
