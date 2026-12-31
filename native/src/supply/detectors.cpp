// @spec 決定的検出のカタカナ語照合
#include "supply/detectors.hpp"

#include "core/analyze.hpp"
#include "frameworks/scan_text.hpp"
#include "supply/relevance.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/ordered.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace anatomia::supply {
namespace {
using frameworks::scan::compare;
// Both borrow the analysis for the lifetime of the lookup that owns them.
using FunctionIndex = std::unordered_map<std::string_view, const FunctionNode*>;
using LayerIndex = std::unordered_map<std::string_view, std::string>;
using Document = std::unordered_set<std::string>;

// The share of the task's matchable vocabulary that a domain must cover.
constexpr double kDomainThreshold = 0.15;
constexpr std::size_t kMaxDomains = 5;

// Verbs that phrase a task. They say nothing about which domain the task belongs to.
constexpr std::array<std::string_view, 15> kTaskStopwords{"実装", "対応", "追加", "修正", "変更",
                                                          "作成", "削除", "更新", "実行", "導入",
                                                          "改善", "調査", "確認", "整理", "検討"};

// Tokens made of hiragana alone are grammar, present in almost any sentence.
bool carries_meaning(std::string_view token) {
    if (std::ranges::contains(kTaskStopwords, token)) return false;
    return !std::ranges::all_of(lapilli::text::to_utf16(token),
                                [](char16_t unit) { return unit >= 0x3040 && unit <= 0x309f; });
}

FunctionIndex function_index(const core::AnalysisContext& ctx) {
    FunctionIndex index;
    for (const auto& function : ctx.functions)
        if (function.id && !function.id->value.empty()) index[function.id->value] = &function;
    return index;
}

// The first path segment below the repository, unless the file lies at its root.
std::optional<std::string> layer_of(std::string_view repo, std::string_view file) {
    const auto path = frameworks::scan::relative(repo, file);
    if (path.starts_with("..")) return std::nullopt;
    for (const auto& segment : lapilli::text::split(path, '/')) {
        if (segment.empty()) continue;
        if (segment.contains('.')) return std::nullopt;
        return segment;
    }
    return std::nullopt;
}

// Assign every domain the layer which holds most of its implementors.
LayerIndex layer_index(const core::AnalysisContext& ctx, const FunctionIndex& functions) {
    LayerIndex layers;
    if (!ctx.domains) return layers;
    for (const auto& domain : *ctx.domains) {
        lapilli::OrderedMap<std::string, std::size_t> counts;
        for (const auto& anchor : domain.implementors) {
            const auto function = functions.find(anchor.value);
            if (function == functions.end()) continue;
            auto layer = layer_of(ctx.repo_path, function->second->source_range.file_path);
            if (layer) counts.set(*layer, counts.get_copy(*layer).value_or(0) + 1);
        }
        const auto best = std::ranges::max_element(counts, [](const auto& left, const auto& right) {
            if (left.second != right.second) return left.second < right.second;
            return compare(left.first, right.first) > 0;
        });
        if (best != counts.end()) layers[domain.domain] = best->first;
    }
    return layers;
}

std::vector<Document> domain_documents(const core::AnalysisContext& ctx) {
    const auto functions = function_index(ctx);
    std::vector<Document> documents;
    for (const auto& domain : *ctx.domains) {
        auto text = domain.domain + " " + domain.description.value_or("");
        for (const auto& anchor : domain.implementors)
            if (const auto found = functions.find(anchor.value); found != functions.end())
                text += " " + found->second->name + " " + found->second->signature;
        auto tokens = tokenize_relevance_text(text);
        documents.emplace_back(std::make_move_iterator(tokens.begin()),
                               std::make_move_iterator(tokens.end()));
    }
    return documents;
}

struct Weight {
    std::string token;
    double value;
};

// Inverse document frequency in task order. A token that no domain uses is unmatchable, not rare.
std::vector<Weight> token_weights(std::string_view task, std::span<const Document> documents) {
    std::vector<Weight> weights;
    std::unordered_set<std::string> seen;
    const auto total = static_cast<double>(documents.size());
    for (auto& token : tokenize_relevance_text(task)) {
        if (!carries_meaning(token) || !seen.insert(token).second) continue;
        const auto frequency = std::ranges::count_if(
            documents, [&](const auto& document) { return document.contains(token); });
        if (frequency == 0) continue;
        weights.push_back(
            {std::move(token), std::log((total + 1) / (static_cast<double>(frequency) + 1)) + 1});
    }
    return weights;
}
} // namespace

std::vector<DomainScore> score_domains(const core::AnalysisContext& ctx, std::string_view task) {
    if (!ctx.domains) return {};
    const auto documents = domain_documents(ctx);
    const auto weights = token_weights(task, documents);
    double matchable = 0;
    for (const auto& weight : weights) matchable += weight.value;
    if (matchable == 0) return {};

    std::vector<DomainScore> scores;
    for (std::size_t i = 0; i < documents.size(); ++i) {
        double matched = 0;
        for (const auto& weight : weights)
            if (documents.at(i).contains(weight.token)) matched += weight.value;
        const auto score = matched / matchable;
        if (score >= kDomainThreshold) scores.push_back({ctx.domains->at(i).domain, score});
    }
    std::ranges::stable_sort(scores, [](const auto& left, const auto& right) {
        if (left.score != right.score) return left.score > right.score;
        return compare(left.name, right.name) < 0;
    });
    if (scores.size() > kMaxDomains) scores.resize(kMaxDomains);
    for (auto& entry : scores) entry.score = lapilli::js_math::js_round(entry.score * 1000) / 1000;
    return scores;
}

DomainDetector context_domain_detector(const core::AnalysisContext& ctx) {
    return [&ctx](const LandingTask& task) -> SupplyResult<std::vector<std::string>> {
        std::vector<std::string> names;
        for (auto& entry : score_domains(ctx, task.description))
            names.push_back(std::move(entry.name));
        return names;
    };
}

SiblingLookup context_sibling_lookup(const core::AnalysisContext& ctx) {
    auto functions = function_index(ctx);
    auto layers = layer_index(ctx, functions);
    return [&ctx, functions = std::move(functions), layers = std::move(layers)](
               std::string_view domain,
               std::optional<std::string_view> layer) -> SupplyResult<std::vector<Sibling>> {
        std::vector<Sibling> siblings;
        if (!ctx.domains) return siblings;
        const auto detected =
            std::ranges::find(*ctx.domains, domain, &core::DetectionResult::domain);
        if (detected == ctx.domains->end()) return siblings;
        for (const auto& anchor : detected->implementors) {
            const auto found = functions.find(anchor.value);
            if (found == functions.end()) continue;
            const auto& function = *found->second;
            // The sibling's own layer comes first: src/ has to stand out from third_party/.
            auto own = layer_of(ctx.repo_path, function.source_range.file_path);
            if (!own && layer) own = std::string{*layer};
            if (!own)
                if (const auto usual = layers.find(domain); usual != layers.end())
                    own = usual->second;
            siblings.push_back({.anchor = anchor,
                                .name = function.name,
                                .layer = std::move(own),
                                .references = ctx.graph.fan_counts(anchor).fan_in});
        }
        std::ranges::stable_sort(siblings, [](const auto& left, const auto& right) {
            const auto order = compare(left.anchor.value, right.anchor.value);
            return order != 0 ? order < 0 : compare(left.name, right.name) < 0;
        });
        return siblings;
    };
}

LayerRules context_layer_rules(const core::AnalysisContext& ctx) {
    return {.layer_for = [layers = layer_index(ctx, function_index(ctx))](
                             std::string_view domain) -> std::optional<std::string> {
        const auto found = layers.find(domain);
        if (found == layers.end()) return std::nullopt;
        return found->second;
    }};
}

LandingInjections landing_injections(const core::AnalysisContext& ctx) {
    return {.detector = context_domain_detector(ctx),
            .layer_rules = context_layer_rules(ctx),
            .siblings = context_sibling_lookup(ctx)};
}

SupplyResult<std::vector<Landing>> landings_for_task(const core::AnalysisContext& ctx,
                                                     const LandingTask& task) {
    const auto injections = landing_injections(ctx);
    return resolve_landing(task, injections.detector, injections.layer_rules, injections.siblings);
}
} // namespace anatomia::supply
