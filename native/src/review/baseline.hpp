// Domain: supply-verify
#pragma once

#include "review/build.hpp"
#include "review/error.hpp"

#include <lapilli/ordered.hpp>

#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace anatomia::review {

// Previously acknowledged findings grouped by fingerprint scheme.
struct ReviewBaseline {
    lapilli::OrderedSet<std::string> violations;
    lapilli::OrderedSet<std::string> structural_dup;
    lapilli::OrderedSet<std::string> cycles;
    lapilli::OrderedSet<std::string> domain_coupling;
};

// Join rule and evidence with a single NUL separator.
[[nodiscard]] std::string fingerprint_violation(const ReviewViolation& violation);
// Use the anchor shared by the structural copies.
[[nodiscard]] std::string fingerprint_dup(const ReviewDup& dup);
// Identify a cycle by its ordered file and line locations.
[[nodiscard]] std::string fingerprint_cycle(std::span<const ReviewLocation> cycle);
// Identify a directed domain pair independently of its edge count.
[[nodiscard]] std::string fingerprint_coupling(const ReviewDomainCoupling& coupling);
// A missing or unreadable baseline is an empty set of known findings.
[[nodiscard]] ReviewResult<ReviewBaseline> load_baseline(std::string_view path);
// Persist the report's fingerprints as an editable JSON baseline.
[[nodiscard]] ReviewResult<std::monostate> save_baseline(std::string_view path,
                                                         const ReviewReport& report);
// Filter acknowledged findings while retaining the original report.
[[nodiscard]] ReviewReport apply_baseline(const ReviewReport& report,
                                          const ReviewBaseline& baseline);

} // namespace anatomia::review
