// @spec 層ごとのレビュー（`--by-layer`、A-9）
#include "review/domain_review_by_layer.hpp"

#include "core/analyze.hpp"
#include "domains/program/layer_paths.hpp"
#include "domains/program/layer_policy.hpp"
#include "frameworks/scan_text.hpp"
#include "review/locator.hpp"

#include <lapilli/js_math.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <utility>

namespace anatomia::review {
namespace {
// Coverage or cohesion below this makes a layer thin.
constexpr double kThinRatio = 0.5;
using Layers = std::map<AnchorId, std::string>;
using Violations = std::map<std::string, std::map<std::string, std::size_t>>;
using DomainLayers = lapilli::OrderedMap<std::string, std::string>;
using domains::LayerPolicy;

ReviewResult<Layers> layers_by_anchor(const core::AnalysisContext& ctx,
                                      const domains::ProgramDomainConfig& config) {
    const detail::Locator locator{ctx};
    Layers result;
    for (const auto& [key, node] : ctx.graph.raw().nodes) {
        if (node.kind != NodeKind::Function && node.kind != NodeKind::Method) continue;
        const auto layer =
            domains::layer_of_path(config, locator.file(node.source_range.file_path));
        if (!layer) return Unexpected{ReviewFailure{ReviewError::Analysis, layer.error().message}};
        result.insert_or_assign(node.id, layer->value_or(std::string{kUnclassifiedLayer}));
    }
    return result;
}

// A domain belongs to the layer that holds most of its implementors.
DomainLayers layers_by_domain(const std::vector<domains::DetectionResult>& detections,
                              const Layers& layers) {
    DomainLayers result;
    for (const auto& detection : detections) {
        lapilli::OrderedMap<std::string, std::size_t> counts;
        for (const auto& anchor : detection.implementors) {
            const auto found = layers.find(anchor);
            const auto layer =
                found == layers.end() ? std::string{kUnclassifiedLayer} : found->second;
            const auto* count = counts.get(layer);
            counts.set(layer, (count ? *count : 0) + 1);
        }
        const auto winner = std::ranges::min_element(counts, [](const auto& a, const auto& b) {
            if (a.second != b.second) return a.second > b.second;
            return frameworks::scan::compare(a.first, b.first) < 0;
        });
        result.set(detection.domain,
                   winner == counts.end() ? std::string{kUnclassifiedLayer} : winner->first);
    }
    return result;
}

// Count forbidden call edges, not pairs of domains.
Violations forbidden_edges(const core::AnalysisContext& ctx, const Layers& layers,
                           const LayerPolicy& policy) {
    Violations result;
    for (const auto& [key, node] : ctx.graph.raw().nodes) {
        const auto from = layers.find(node.id);
        if (from == layers.end()) continue;
        for (const auto& edge : ctx.graph.edges_from(node.id, EdgeKind::Calls)) {
            const auto to = layers.find(edge.to);
            if (to == layers.end() || to->second == from->second) continue;
            // A layer unknown to the policy is no violation.
            if (policy.allows(from->second, to->second).value_or(true)) continue;
            ++result[from->second][to->second];
        }
    }
    return result;
}

// Declared layers in their order, then the others by name. The unclassified rest comes last.
std::vector<std::string> order_layers(std::set<std::string> names, const LayerPolicy& policy) {
    std::vector<std::string> result;
    for (const auto& layer : policy.layers)
        if (names.contains(layer)) result.push_back(layer);
    for (const auto& layer : result) names.erase(layer);
    const auto unclassified = names.erase(std::string{kUnclassifiedLayer}) > 0;
    std::vector<std::string> rest(names.begin(), names.end());
    detail::sort_text(rest);
    result.insert(result.end(), rest.begin(), rest.end());
    // Even a declared layer of that name is followed by the leftover bucket.
    if (unclassified || std::ranges::find(result, kUnclassifiedLayer) != result.end())
        result.emplace_back(kUnclassifiedLayer);
    return result;
}

std::vector<std::string> layer_findings(const LayerReviewEntry& entry) {
    std::vector<std::string> findings;
    if (entry.functions > 0 && entry.coverage < kThinRatio)
        findings.push_back("ドメイン被覆が薄い (" + std::to_string(entry.assigned) + "/" +
                           std::to_string(entry.functions) + ")");
    if (entry.layer == kUnclassifiedLayer && entry.functions > 0)
        findings.push_back("層に分類されていない関数が " + std::to_string(entry.functions) +
                           " 件ある");
    if (entry.violating_dependencies > 0) {
        std::string targets;
        for (const auto& item : entry.violations) {
            if (!targets.empty()) targets += ", ";
            targets += item.to + ":" + std::to_string(item.edges);
        }
        findings.push_back("層宣言に反する依存 " + std::to_string(entry.violating_dependencies) +
                           " 件 (" + targets + ")");
    }
    if (entry.cohesion && *entry.cohesion < kThinRatio)
        findings.push_back("層内ドメインの凝集が低い (" +
                           lapilli::js_math::js_to_fixed(*entry.cohesion, 2) + ")");
    detail::sort_text(findings);
    return findings;
}

// Implementor-weighted mean over the domains that touch a call edge.
std::optional<double> mean_cohesion(const std::vector<std::string>& names,
                                    const DomainReviewReport& review) {
    std::map<std::string_view, const DomainReviewEntry*> entries;
    for (const auto& entry : review.domains) entries.insert_or_assign(entry.domain, &entry);
    double weight = 0;
    double sum = 0;
    for (const auto& name : names) {
        const auto found = entries.find(name);
        if (found == entries.end() || !found->second->cohesion) continue;
        const auto implementors = static_cast<double>(found->second->implementors);
        weight += implementors;
        sum += *found->second->cohesion * implementors;
    }
    if (weight == 0) return std::nullopt;
    return sum / weight;
}

void add_violations(LayerReviewEntry& entry, const Violations& violations) {
    const auto found = violations.find(entry.layer);
    if (found == violations.end()) return;
    for (const auto& [to, edges] : found->second) {
        entry.violations.push_back({to, edges});
        entry.violating_dependencies += edges;
    }
    std::ranges::stable_sort(entry.violations, [](const auto& a, const auto& b) {
        return frameworks::scan::compare(a.to, b.to) < 0;
    });
}

DomainReviewByLayerReport::PolicySource source_of(const LayerPolicy& policy) {
    using Source = DomainReviewByLayerReport::PolicySource;
    switch (policy.source) {
        case LayerPolicy::Source::DeclaredAllow: return Source::DeclaredAllow;
        case LayerPolicy::Source::DeclaredOrder: return Source::DeclaredOrder;
        case LayerPolicy::Source::Builtin: break;
    }
    return Source::Builtin;
}
} // namespace

ReviewResult<DomainReviewByLayerReport> build_domain_review_by_layer(
    const core::AnalysisContext& ctx, const DomainReviewReport& review,
    const domains::ProgramDomainConfig& config) {
    const auto policy = domains::build_layer_policy(config);
    const auto layers = layers_by_anchor(ctx, config);
    if (!layers) return Unexpected{layers.error()};
    const auto detections = ctx.domains.value_or(std::vector<domains::DetectionResult>{});
    std::set<AnchorId> claimed;
    for (const auto& detection : detections)
        claimed.insert(detection.implementors.begin(), detection.implementors.end());
    const auto domain_layers = layers_by_domain(detections, *layers);
    const auto violations = forbidden_edges(ctx, *layers, policy);

    std::map<std::string, std::pair<std::size_t, std::size_t>> population;
    std::set<std::string> names;
    for (const auto& [anchor, layer] : *layers) {
        auto& [functions, assigned] = population[layer];
        ++functions;
        assigned += claimed.contains(anchor) ? 1U : 0U;
        names.insert(layer);
    }
    for (const auto& [domain, layer] : domain_layers) names.insert(layer);

    DomainReviewByLayerReport report{.policy_source = source_of(policy),
                                     .layer_order = order_layers(names, policy),
                                     .layers = {}};
    for (const auto& layer : report.layer_order) {
        LayerReviewEntry entry;
        entry.layer = layer;
        for (const auto& [domain, owner] : domain_layers)
            if (owner == layer) entry.domains.push_back(domain);
        detail::sort_text(entry.domains);
        std::tie(entry.functions, entry.assigned) = population[layer];
        entry.unassigned = entry.functions - entry.assigned;
        if (entry.functions > 0)
            entry.coverage =
                static_cast<double>(entry.assigned) / static_cast<double>(entry.functions);
        entry.cohesion = mean_cohesion(entry.domains, review);
        add_violations(entry, violations);
        entry.findings = layer_findings(entry);
        report.layers.push_back(std::move(entry));
    }
    return report;
}

std::string to_string(DomainReviewByLayerReport::PolicySource source) {
    using Source = DomainReviewByLayerReport::PolicySource;
    switch (source) {
        case Source::DeclaredAllow: return "declared-allow";
        case Source::DeclaredOrder: return "declared-order";
        case Source::Builtin: return "builtin";
    }
    return {};
}
} // namespace anatomia::review
