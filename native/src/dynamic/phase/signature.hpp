// Domain: dynamic-analysis
#pragma once

#include "common/expected.hpp"
#include "dynamic/stitch.hpp"
#include "dynamic/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::dynamic {

// Content-addressed phase with sorted active domains and an optional hot domain.
struct PhaseSignature {
    std::string id;
    std::vector<std::string> domains;
    std::optional<std::string> hot_domain;
};

// Zero top_k keeps every domain. Hot-domain identity is enabled by default.
struct SignatureOptions {
    std::optional<double> top_k;
    std::optional<bool> use_hot_domain;
};

// Hash the canonical descriptor of one frame after selecting domains by time.
[[nodiscard]] Expected<PhaseSignature, TraceError> frame_signature(
    const StitchedFrame& frame, const SignatureOptions& options = SignatureOptions{});
// Compare domain sets by intersection over union.
[[nodiscard]] double domain_set_jaccard(std::span<const std::string> a,
                                        std::span<const std::string> b);

} // namespace anatomia::dynamic
