#include "spec/harden.hpp"

#include <lapilli/ordered.hpp>
namespace anatomia::spec {
Link ratify(Link link) {
    link.evidence = LinkEvidence::Explicit;
    link.confidence = 1;
    link.ratified = true;
    return link;
}
namespace {
// Only the highest score within the winning tier may replace an earlier proposal.
bool has_precedence(const Link& candidate, const Link& best) {
    if (candidate.evidence != best.evidence) return best.evidence > candidate.evidence;
    return candidate.confidence > best.confidence;
}
// Preserve the first position of each pair and combine independent tiers only once.
std::vector<Link> reduce_links(std::span<const Link> links, bool combine) {
    struct Group {
        Link best;
        std::optional<double> structural;
        std::optional<double> semantic;
        void accept_evidence(const Link& link) {
            if (has_precedence(link, best)) best = link;
            if (link.evidence == LinkEvidence::Explicit) return;
            auto& score = link.evidence == LinkEvidence::Structural ? structural : semantic;
            if (!score || link.confidence > *score) score = link.confidence;
        }
    };
    lapilli::OrderedMap<std::string, Group> groups;
    for (const auto& link : links) {
        const auto key = link.from.value + "::" + link.to;
        if (!groups.has(key)) groups.set(key, Group{link, {}, {}});
        groups.get(key)->accept_evidence(link);
    }
    std::vector<Link> result;
    for (auto& [key, group] : groups) {
        if (combine && group.best.evidence != LinkEvidence::Explicit && group.structural &&
            group.semantic)
            group.best.confidence = 1 - (1 - *group.structural) * (1 - *group.semantic);
        result.push_back(std::move(group.best));
    }
    return result;
}
} // namespace
std::vector<Link> merge_links(std::span<const Link> links) { return reduce_links(links, false); }
std::vector<Link> combine_evidence(std::span<const Link> links) {
    return reduce_links(links, true);
}
std::vector<Link> harden_loop(std::span<const Link> links,
                              const std::function<bool(const Link&)>& ratify_fn) {
    std::vector<Link> result;
    for (const auto& link : links) result.push_back(ratify_fn(link) ? ratify(link) : link);
    return result;
}
} // namespace anatomia::spec
