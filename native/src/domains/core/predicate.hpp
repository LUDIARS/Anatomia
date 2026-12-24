// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "domains/core/error.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::domains {

// The absolute repository root also permits anchored repo-relative path patterns.
struct FilterContext {
    std::optional<std::string> repo_root;
};

// All supplied constraints must hold. A malformed expression is a separate outcome.
[[nodiscard]] Expected<bool, DomainDiagnostic> matches_filter(
    const CodeNode& node, const NodeFilter& filter, const FilterContext& context = FilterContext{});

// Preserve the graph's node order.
[[nodiscard]] Expected<std::vector<CodeNode>, DomainDiagnostic> select_nodes(
    std::span<const CodeNode> nodes, const NodeFilter& filter,
    const FilterContext& context = FilterContext{});

} // namespace anatomia::domains
