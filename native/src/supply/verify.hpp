#pragma once

#include "common/types.hpp"
#include "supply/error.hpp"
#include "supply/gates/types.hpp"

#include <optional>
#include <span>
#include <vector>

namespace anatomia::supply {

// Specification enforcement and confidence settings for the default gates.
struct VerifyOptions {
    std::optional<bool> strict_spec_linkage;
    std::optional<double> spec_linkage_min_confidence;
};

// Construct the five checks in verification order.
[[nodiscard]] std::vector<gates::Gate> build_default_gates(
    gates::DuplicationDeps dup_deps, const VerifyOptions& options = VerifyOptions{});

// A blocking finding is a successful computation whose Verdict has pass=false.
[[nodiscard]] SupplyResult<Verdict> verify(const gates::DiffInput& input,
                                           std::span<const gates::Gate> gates);

} // namespace anatomia::supply
