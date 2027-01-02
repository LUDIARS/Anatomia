// @spec feature: context 供給（ContextBundle / landing / impact）
#include "core/bundle.hpp"

#include "cache/store.hpp"
#include "common/json_records.hpp"
#include "common/records/fields.hpp"
#include "core/analyze.hpp"
#include "dag/hash.hpp"
#include "entrypoints/config.hpp"
#include "entrypoints/context.hpp"
#include "graph/cache.hpp"
#include "supply/bundle.hpp"
#include "supply/detectors.hpp"
#include "supply/gates/findings.hpp"
#include "supply/relevance.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <string_view>
#include <unordered_set>
#include <utility>

namespace anatomia::core {
namespace {
using supply::SupplyError;
using supply::SupplyFailure;
using supply::SupplyResult;

constexpr double kTopClauses = 12;
constexpr double kTopExemplars = 5;
constexpr double kMaxBundleBytes = 32768;
constexpr std::size_t kImpactLimit = 50;
constexpr std::string_view kNul{"\0", 1};

Unexpected<SupplyFailure> failure(SupplyError code, std::string_view message) {
    return Unexpected{SupplyFailure{code, std::string{message}}};
}

std::string sorted_list(std::vector<std::string> items) {
    std::ranges::sort(items, lapilli::text::JsLess{});
    return supply::detail::join(items, ",");
}

// Every field of the context which the bundle reads, so that no stale bundle is served.
std::string context_digest_input(const AnalysisContext& ctx) {
    std::string text;
    if (ctx.spec_clauses)
        for (const auto& clause : *ctx.spec_clauses)
            text.append(clause.id + "|" + clause.heading + "|" + clause.text).append(kNul);
    text.append(kNul);
    if (ctx.domains) {
        for (const auto& domain : *ctx.domains) {
            std::vector<std::string> ids;
            for (const auto& anchor : domain.implementors) ids.push_back(anchor.value);
            text.append("domain|" + domain.domain + "|" + sorted_list(std::move(ids))).append(kNul);
        }
    }
    text.append(kNul);
    if (ctx.policy_results) {
        for (const auto& policy : *ctx.policy_results) {
            const auto active = !policy.implementors.empty() || !policy.violations.empty();
            text.append("policy|" + policy.domain + (active ? "|active" : "|inactive"))
                .append(kNul);
        }
    }
    text.append(kNul);
    if (ctx.rules)
        for (const auto& rule : *ctx.rules)
            text.append(lapilli::json::stringify(records::encode(rule))).append(kNul);
    return text;
}

SupplyResult<std::string> cache_key(const AnalysisContext& ctx, const BundleRequest& req) {
    const auto files = graph::files_content_key(ctx.files);
    if (!files) return failure(SupplyError::Digest, "files content key");
    const auto revision = entrypoints::compute_entry_point_config_revision(ctx.repo_path);
    if (!revision) return failure(SupplyError::Digest, revision.error().message);
    const auto number = [](const std::optional<double>& value, double fallback) {
        return lapilli::json::number_to_js_string(value.value_or(fallback));
    };
    std::string text = req.task;
    text.append(kNul)
        .append(sorted_list(req.domain_hints.value_or(std::vector<std::string>{})))
        .append(kNul)
        .append(supply::kRelevanceVersion)
        .append("|" + number(req.top_clauses, kTopClauses))
        .append("|" + number(req.top_exemplars, kTopExemplars))
        .append("|" + number(req.max_bundle_bytes, kMaxBundleBytes))
        .append(kNul)
        .append(*files)
        .append(kNul)
        .append(*revision)
        .append(kNul)
        .append(context_digest_input(ctx));
    const auto digest = dag::sha256_hex(text);
    if (!digest) return failure(SupplyError::Digest, "bundle cache key");
    return cache::versioned_key(*digest, "bundle", supply::kBundleCacheVersion);
}

std::vector<AnchorId> impact_radius(const AnalysisContext& ctx,
                                    const std::vector<AnchorId>& landing_anchors) {
    using Options = graph::TraversalOptions;
    const Options options{.max_depth = 2,
                          .kinds = std::vector{EdgeKind::Calls},
                          .direction = Options::Direction::Both};
    std::vector<AnchorId> result;
    std::unordered_set<std::string> seen;
    for (const auto& anchor : landing_anchors) {
        for (const auto& node : ctx.graph.reachable(anchor, options)) {
            if (!seen.insert(node.id.value).second) continue;
            result.push_back(node.id);
            if (result.size() >= kImpactLimit) return result;
        }
    }
    return result;
}

// A policy never becomes a semantic domain, but one which matched code still contributes rules.
std::vector<Rule> applicable_rules(const AnalysisContext& ctx,
                                   const std::vector<std::string>& existing_domains) {
    std::unordered_set<std::string_view> active(existing_domains.begin(), existing_domains.end());
    if (ctx.policy_results)
        for (const auto& policy : *ctx.policy_results)
            if (!policy.implementors.empty() || !policy.violations.empty())
                active.insert(policy.domain);
    std::vector<Rule> rules;
    if (ctx.rules)
        for (const auto& rule : *ctx.rules)
            if (active.contains(std::string_view{rule.id}.substr(0, rule.id.find('/'))))
                rules.push_back(rule);
    return rules;
}

// Drop the least relevant clauses first, then exemplars, until the JSON fits.
SupplyResult<ContextBundle> fitting_bundle(supply::BundleInputs inputs, double max_bytes) {
    for (;;) {
        auto assembled = supply::assemble_bundle(inputs);
        if (!assembled) return Unexpected{assembled.error()};
        const auto fits =
            !std::isfinite(max_bytes) || max_bytes <= 0 ||
            static_cast<double>(
                lapilli::json::stringify(records::encode(assembled->bundle)).size()) <= max_bytes;
        if (fits || (inputs.spec_clauses.empty() && inputs.exemplars.empty()))
            return std::move(assembled->bundle);
        if (!inputs.spec_clauses.empty())
            inputs.spec_clauses.pop_back();
        else
            inputs.exemplars.pop_back();
    }
}

SupplyResult<ContextBundle> assemble(const AnalysisContext& ctx, const BundleRequest& req) {
    supply::RelevanceOptions relevance;
    relevance.top_clauses = req.top_clauses.value_or(kTopClauses);
    relevance.top_exemplars = req.top_exemplars.value_or(kTopExemplars);
    supply::BundleInputs inputs;
    if (ctx.spec_clauses)
        inputs.spec_clauses = supply::rank_spec_clauses(req.task, *ctx.spec_clauses, relevance);
    inputs.exemplars = supply::rank_exemplars(req.task, ctx.functions, relevance);

    const auto landings =
        supply::landings_for_task(ctx, {.description = req.task, .domain_hints = req.domain_hints});
    if (!landings) return Unexpected{landings.error()};
    for (const auto& landing : *landings)
        if (landing.anchor) inputs.landing_anchors.push_back(*landing.anchor);
    // The first anchor in this order is also the one whose entry points are listed.
    std::ranges::sort(inputs.landing_anchors, lapilli::text::JsLess{}, &AnchorId::value);
    inputs.impact_radius = impact_radius(ctx, inputs.landing_anchors);
    if (ctx.domains)
        for (const auto& domain : *ctx.domains)
            if (!domain.implementors.empty()) inputs.existing_domains.push_back(domain.domain);
    inputs.rules = applicable_rules(ctx, inputs.existing_domains);
    auto entries = entrypoints::nearest_entries_for(
        ctx, inputs.landing_anchors.empty() ? std::optional<AnchorId>{}
                                            : std::optional{inputs.landing_anchors.front()});
    if (!entries) return failure(SupplyError::Analysis, entries.error().message);
    inputs.nearest_entries = std::move(*entries);
    return fitting_bundle(std::move(inputs), req.max_bundle_bytes.value_or(kMaxBundleBytes));
}
} // namespace

SupplyResult<ContextBundle> build_context_bundle(const AnalysisContext& ctx,
                                                 const BundleRequest& req,
                                                 supply::BundleCache* bundle_cache) {
    std::shared_ptr<supply::BundleCache> shared;
    if (!bundle_cache) {
        auto resolved = supply::shared_bundle_cache();
        if (!resolved) return Unexpected{resolved.error()};
        shared = std::move(*resolved);
        bundle_cache = shared.get();
    }
    const auto key = cache_key(ctx, req);
    if (!key) return Unexpected{key.error()};
    if (const auto cached = bundle_cache->get(*key))
        if (auto bundle = records::detail::decode<ContextBundle>(*cached))
            return std::move(*bundle);
    auto bundle = assemble(ctx, req);
    if (!bundle) return bundle;
    const auto stored = bundle_cache->set(*key, records::encode(*bundle));
    if (!stored) return failure(SupplyError::Cache, stored.error());
    return bundle;
}
} // namespace anatomia::core
