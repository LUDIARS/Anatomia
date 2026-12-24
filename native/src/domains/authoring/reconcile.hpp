// Domain: domain-modeling
#pragma once

#include "domains/authoring/error.hpp"
#include "domains/authoring/types.hpp"

#include <span>

namespace anatomia::domains {

// Explicitly opt in to replacing protected fields during reconciliation.
struct ReconcileOptions {
    bool force = false;
};

// Apply incoming drafts by name and report what changed and what was kept.
[[nodiscard]] AuthoringResult<ReconcileResult> reconcile_drafts(
    std::span<const EditableDomainDef> existing, std::span<const DomainDraft> drafts,
    ReconcileOptions opts = ReconcileOptions{});

} // namespace anatomia::domains
