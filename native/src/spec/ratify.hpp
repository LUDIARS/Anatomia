// Domain: spec-linkage
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "spec/error.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::spec {

// Borrowed from the caller's current analysis for the duration of ratify_link.
struct RatifyLinkRequestView {
    std::string_view repo_root;
    std::string_view from;
    std::string_view to;
    std::span<const Link> links;
    std::span<const SpecClause> spec_clauses;
};

using RatifyLinkRequest = RatifyLinkRequestView;

// A persisted decision may originate from a proposal or a new human-specified pair.
struct RatifyLinkResult {
    Link link;
    std::string path;
    bool was_proposed = false;
};

// MissingEndpoints and UnknownClause identify the two SpecLinkRatifyError cases.
using SpecLinkRatifyError = SpecDiagnostic;

// Resolve the clause against the current analysis before updating the committed artifact.
[[nodiscard]] Expected<RatifyLinkResult, SpecLinkRatifyError> ratify_link(
    const RatifyLinkRequest& request);

} // namespace anatomia::spec
