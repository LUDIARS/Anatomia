// @spec verify — 5 ゲート検証パイプライン
#include "supply/gates/duplication.hpp"

#include "supply/gates/findings.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace anatomia::supply {
namespace {
constexpr double kDefaultSimilarity = 0.85;

double cosine(std::span<const double> left, std::span<const double> right) {
    double dot = 0;
    double left_norm = 0;
    double right_norm = 0;
    for (std::size_t i = 0; i < std::min(left.size(), right.size()); ++i) {
        dot += left[i] * right[i];
        left_norm += left[i] * left[i];
        right_norm += right[i] * right[i];
    }
    if (left_norm == 0 || right_norm == 0) return 0;
    return dot / (std::sqrt(left_norm) * std::sqrt(right_norm));
}

// Order by anchor, so that the text does not depend on the order in the diff.
std::string changed_text(const DiffInput& input) {
    std::vector<const FunctionNode*> functions;
    for (const auto& function : input.changed)
        if (function.id) functions.push_back(&function);
    std::ranges::stable_sort(
        functions, lapilli::text::JsLess{}, [](const FunctionNode* function) -> std::string_view {
            return function->id ? std::string_view{function->id->value} : std::string_view{};
        });
    std::vector<std::string> lines;
    for (const auto* function : functions)
        lines.push_back(function->name + " " + function->signature);
    return detail::join(lines, "\n");
}

std::string percent(double value) { return lapilli::js_math::js_to_fixed(value * 100, 0); }

SupplyResult<GateResult> run(const DuplicationDeps& deps, const DiffInput& input) {
    GateResult passed{.gate = GateResult::Gate::Duplication,
                      .pass = true,
                      .anchors = {},
                      .suggestion = std::nullopt};
    if (!input.domain_cards || input.domain_cards->empty()) return passed;
    auto cards = *input.domain_cards;
    std::ranges::stable_sort(cards, lapilli::text::JsLess{}, &DiffInput::DomainCardText::domain);
    std::vector<std::string> texts{changed_text(input)};
    for (const auto& card : cards) texts.push_back(card.text);
    const auto vectors = deps.embed(texts);
    if (!vectors) return Unexpected{SupplyFailure{SupplyError::Embedding, vectors.error().message}};
    if (vectors->empty()) return passed;

    double worst = -1;
    std::string_view worst_domain;
    for (std::size_t i = 0; i < cards.size() && i + 1 < vectors->size(); ++i) {
        const auto similarity = cosine(vectors->front(), vectors->at(i + 1));
        if (similarity > worst) {
            worst = similarity;
            worst_domain = cards.at(i).domain;
        }
    }
    const auto threshold = deps.similarity_threshold.value_or(kDefaultSimilarity);
    if (worst < threshold) return passed;
    return GateResult{.gate = GateResult::Gate::Duplication,
                      .pass = false,
                      .anchors = detail::sorted_anchors(changed_anchors(input)),
                      .suggestion = "New code is " + percent(worst) +
                                    "% similar to existing domain \"" + std::string{worst_domain} +
                                    "\" (threshold " + percent(threshold) +
                                    "%). Extend the existing domain instead of reimplementing it."};
}
} // namespace

Gate duplication_gate(DuplicationDeps deps) {
    return {.name = GateResult::Gate::Duplication,
            .severity = RuleSeverity::Block,
            .run = [deps = std::move(deps)](const DiffInput& input) { return run(deps, input); }};
}
} // namespace anatomia::supply
