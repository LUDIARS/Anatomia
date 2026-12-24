// Domain: domain-modeling
#pragma once

#include "domains/workflow/orphan_proposals.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

// Include the human supplement with the accepted generated draft.
struct ApprovedOrphanDomainProposal : OrphanDomainProposal {
    std::string human_supplement;
};

// Choose a repository-relative destination from the approved domain name.
[[nodiscard]] WorkflowResult<std::string> approved_domain_spec_relative_path(std::string_view name);
// Render the approved scope, evidence and human additions to the spec document.
[[nodiscard]] WorkflowResult<std::string> render_approved_domain_spec(
    const ApprovedOrphanDomainProposal& proposal);
// Write the approved spec set and report the resulting paths.
[[nodiscard]] WorkflowResult<std::vector<std::string>> save_approved_domain_specs(
    std::string_view repo_root, std::span<const ApprovedOrphanDomainProposal> proposals) noexcept;

} // namespace anatomia::domains
