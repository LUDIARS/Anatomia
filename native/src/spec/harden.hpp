// Domain: spec-linkage
#pragma once

#include "common/types.hpp"

#include <functional>
#include <span>
#include <vector>

namespace anatomia::spec {

// Promote a copy of a proposed link to explicit, ratified evidence.
[[nodiscard]] Link ratify(Link link);

// Keep the strongest evidence per pair, preserving first insertion order.
[[nodiscard]] std::vector<Link> merge_links(std::span<const Link> links);

// Combine independent structural and semantic confidence scores with noisy-OR.
[[nodiscard]] std::vector<Link> combine_evidence(std::span<const Link> links);

// Apply the caller's ratification decisions without mutating the proposals.
[[nodiscard]] std::vector<Link> harden_loop(std::span<const Link> links,
                                            const std::function<bool(const Link&)>& ratify_fn);

} // namespace anatomia::spec
