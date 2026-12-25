// @spec 仕様リンク
#include "spec/ratify.hpp"

#include "spec/harden.hpp"
#include "spec/persist.hpp"

#include <algorithm>

namespace anatomia::spec {
Expected<RatifyLinkResult, SpecLinkRatifyError> ratify_link(const RatifyLinkRequest& request) {
    if (request.from.empty() || request.to.empty())
        return Unexpected(SpecDiagnostic{SpecError::MissingEndpoints,
                                         "ratify requires both a from anchor and a to clause id"});
    if (std::ranges::find(request.spec_clauses, request.to, &SpecClause::id) ==
        request.spec_clauses.end())
        return Unexpected(
            SpecDiagnostic{SpecError::UnknownClause,
                           "no such spec clause \"" + std::string(request.to) +
                               "\" — ratification must target a clause from the current analysis"});
    const auto proposal = std::ranges::find_if(request.links, [&](const Link& link) {
        return link.from.value == request.from && link.to == request.to;
    });
    const bool proposed = proposal != request.links.end();
    auto link = ratify(proposed ? *proposal
                                : Link{{std::string(request.from)},
                                       std::string(request.to),
                                       1,
                                       LinkEvidence::Explicit,
                                       {}});
    auto existing = load_ratified_links(request.repo_root);
    if (!existing) return Unexpected(existing.error());
    existing->push_back(link);
    auto path = save_ratified_links(request.repo_root, merge_links(*existing));
    if (!path) return Unexpected(path.error());
    return RatifyLinkResult{std::move(link), std::move(*path), proposed};
}
} // namespace anatomia::spec
