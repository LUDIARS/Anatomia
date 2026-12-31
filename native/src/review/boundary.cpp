// @spec feature: 決定的ドメイン taxonomy レビュー
#include "review/boundary.hpp"

#include "domains/core/detect.hpp"
#include "graph/query.hpp"
#include "review/locator.hpp"

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace anatomia::review {
namespace {
constexpr double kDefaultRounds = 10;
constexpr std::size_t kMinimumVotes = 2;

struct JsOrder {
    bool operator()(const AnchorId& left, const AnchorId& right) const {
        return detail::compare(left.value, right.value) < 0;
    }
};
// Iteration in JS string order makes the propagation deterministic.
using Labels = std::map<AnchorId, std::string, JsOrder>;
using Neighbors = std::map<AnchorId, std::set<AnchorId, JsOrder>, JsOrder>;

// Votes in descending order. Ties resolve to the smallest domain name.
std::vector<DriftVote> tally(const Neighbors& neighbors, const AnchorId& id, const Labels& labels) {
    const auto found = neighbors.find(id);
    if (found == neighbors.end()) return {};
    std::map<std::string, std::size_t> counts;
    for (const auto& neighbor : found->second)
        if (const auto label = labels.find(neighbor); label != labels.end())
            ++counts[label->second];
    std::vector<DriftVote> votes;
    votes.reserve(counts.size());
    for (const auto& [domain, count] : counts) votes.push_back({domain, count});
    std::ranges::stable_sort(votes, [](const auto& a, const auto& b) {
        return a.count != b.count ? a.count > b.count : detail::compare(a.domain, b.domain) < 0;
    });
    return votes;
}

// Every implementor starts in the smallest domain that claims it.
Labels seed_labels(std::span<const domains::DetectionResult> detections) {
    auto owners = domains::semantic_detection_results(detections);
    std::ranges::stable_sort(owners, [](const auto& a, const auto& b) {
        return detail::compare(a.domain, b.domain) < 0;
    });
    Labels seeds;
    for (const auto& owner : owners)
        for (const auto& anchor : owner.implementors) seeds.try_emplace(anchor, owner.domain);
    return seeds;
}

Neighbors call_neighbors(const graph::CodeGraphQuery& graph, std::span<const AnchorId> ids) {
    Neighbors neighbors;
    for (const auto& id : ids) {
        for (const auto& edge : graph.edges_from(id, EdgeKind::Calls)) {
            if (edge.from == edge.to) continue;
            neighbors[edge.from].insert(edge.to);
            neighbors[edge.to].insert(edge.from);
        }
    }
    // An endpoint outside the graph has no neighborhood of its own.
    const std::set<AnchorId> known(ids.begin(), ids.end());
    std::erase_if(neighbors, [&](const auto& entry) { return !known.contains(entry.first); });
    return neighbors;
}

// Seeds never change. A round without a change ends the propagation early.
Labels propagate(const Labels& seeds, const Neighbors& neighbors, std::span<const AnchorId> ids,
                 double rounds) {
    auto labels = seeds;
    for (double round = 0; round < rounds; ++round) {
        bool changed = false;
        for (const auto& id : ids) {
            if (seeds.contains(id)) continue;
            const auto votes = tally(neighbors, id, labels);
            if (votes.empty()) continue;
            const auto [entry, inserted] = labels.try_emplace(id, votes.front().domain);
            if (!inserted && entry->second == votes.front().domain) continue;
            entry->second = votes.front().domain;
            changed = true;
        }
        if (!changed) break;
    }
    return labels;
}
} // namespace

ReviewResult<std::vector<BoundaryDrift>> detect_boundary_drift(
    const graph::CodeGraphQuery& graph, std::span<const domains::DetectionResult> detections,
    const BoundaryDriftOptions& opts) {
    std::vector<BoundaryDrift> findings;
    const auto seeds = seed_labels(detections);
    if (seeds.empty()) return findings;
    std::vector<AnchorId> ids;
    for (const auto& entry : graph.raw().nodes) ids.push_back(entry.second.id);
    detail::sort_anchors(ids);
    const auto neighbors = call_neighbors(graph, ids);
    const auto labels = propagate(seeds, neighbors, ids, opts.rounds.value_or(kDefaultRounds));
    for (const auto& [id, assigned] : seeds) {
        auto votes = tally(neighbors, id, labels);
        if (votes.empty()) continue;
        const auto& winner = votes.front();
        if (winner.domain == assigned || winner.count < kMinimumVotes) continue;
        findings.push_back({.anchor = id,
                            .domain = assigned,
                            .suggested = winner.domain,
                            .votes = std::move(votes)});
    }
    return findings;
}
} // namespace anatomia::review
