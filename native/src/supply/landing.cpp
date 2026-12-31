// @spec 着地点のみ（where）
#include "supply/landing.hpp"

#include "common/js/text.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <utility>

namespace anatomia::supply {
namespace {
constexpr double kPrecedent = 0.9;    // a sibling exists
constexpr double kLayerOnly = 0.5;    // only the layer is known
constexpr double kNovelDomain = 0.25; // neither a layer nor a sibling

// The repository's own code comes first, most exemplary layer first.
constexpr std::array<std::string_view, 6> kPreferred{"src",    "app",      "samples",
                                                     "sample", "examples", "example"};
// Copied third-party code is nobody's convention.
constexpr std::array<std::string_view, 9> kVendored{"third_party", "thirdparty", "3rdparty",
                                                    "vendor",      "vendors",    "extern",
                                                    "external",    "deps",       "node_modules"};

std::size_t layer_rank(const std::optional<std::string>& layer) {
    constexpr auto kUnknown = kPreferred.size() + 1;
    if (!layer) return kUnknown;
    const auto lower = js::to_lower(*layer);
    const auto& name = lower ? *lower : *layer;
    const auto* const preferred = std::ranges::find(kPreferred, name);
    if (preferred != kPreferred.end())
        return static_cast<std::size_t>(preferred - kPreferred.begin());
    return std::ranges::contains(kVendored, name) ? kUnknown + 1 : kUnknown;
}

bool precedes(const Sibling& left, const Sibling& right) {
    const auto left_rank = layer_rank(left.layer);
    const auto right_rank = layer_rank(right.layer);
    if (left_rank != right_rank) return left_rank < right_rank;
    const auto left_count = left.references.value_or(0);
    const auto right_count = right.references.value_or(0);
    if (left_count != right_count) return left_count > right_count;
    const auto anchors = lapilli::text::js_compare(left.anchor.value, right.anchor.value);
    if (anchors != 0) return anchors < 0;
    return lapilli::text::js_compare(left.name, right.name) < 0;
}

Landing propose(const std::string& domain, std::optional<std::string> layer) {
    Landing landing;
    landing.domain = domain;
    // An empty layer name is as unknown as a missing one.
    if (layer && !layer->empty()) {
        landing.confidence = kLayerOnly;
        landing.proposal = "No existing sibling for domain \"" + domain +
                           "\"; create it in layer \"" + *layer +
                           "\". This choice becomes the precedent (hardening).";
        landing.layer = std::move(layer);
    } else {
        landing.confidence = kNovelDomain;
        landing.proposal = "Novel domain \"" + domain +
                           "\": no layer rule and no sibling. Decide a layer first, then a "
                           "location; the decision hardens into precedent.";
    }
    return landing;
}
} // namespace

std::optional<Sibling> pick_precedent(std::span<const Sibling> siblings) {
    // The first of the equal siblings wins, as it does after a stable sort.
    const auto best = std::ranges::min_element(siblings, precedes);
    if (best == siblings.end()) return std::nullopt;
    return *best;
}

SupplyResult<std::vector<Landing>> resolve_landing(const LandingTask& task,
                                                   const DomainDetector& detector,
                                                   const LayerRules& layer_rules,
                                                   const SiblingLookup& siblings) {
    std::vector<std::string> found;
    if (task.domain_hints && !task.domain_hints->empty()) {
        found = *task.domain_hints;
    } else {
        auto detected = detector(task);
        if (!detected) return Unexpected{detected.error()};
        found = std::move(*detected);
    }
    std::ranges::sort(found, lapilli::text::JsLess{});
    const auto repeated = std::ranges::unique(found);
    found.erase(repeated.begin(), repeated.end());

    std::vector<Landing> landings;
    for (const auto& domain : found) {
        auto layer = layer_rules.layer_for(domain);
        const auto candidates = siblings(domain, layer);
        if (!candidates) return Unexpected{candidates.error()};
        const auto precedent = pick_precedent(*candidates);
        if (!precedent) {
            landings.push_back(propose(domain, std::move(layer)));
            continue;
        }
        landings.push_back({.domain = domain,
                            .anchor = precedent->anchor,
                            .layer = precedent->layer ? precedent->layer : layer,
                            .confidence = kPrecedent,
                            .proposal = std::nullopt});
    }
    return landings;
}
} // namespace anatomia::supply
