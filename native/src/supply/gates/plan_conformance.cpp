#include "supply/gates/plan_conformance.hpp"

#include "supply/plan/detail.hpp"

#include <lapilli/text.hpp>

namespace anatomia::supply {

// Advisory: a plan is a forecast made before the code existed, so this result never decides the
// verdict. It runs once over the whole diff, because a file is off the plan only when no item
// claims it.
SupplyResult<GateResult> plan_conformance_gate(const Plan& plan,
                                               std::span<const std::string> changed_paths,
                                               const PlanConformanceOptions& options) {
    const auto conformance = evaluate_plan_conformance(plan, changed_paths, options);
    if (!conformance) return Unexpected{conformance.error()};
    std::vector<std::string> critical, suggestions;
    const auto repo = options.repo.value_or("");
    for (const auto& item : plan.items)
        if (item.ux_critical && (repo.empty() || item.repo == repo))
            critical.push_back(item.domain);
    // First, so that the reviewer sees the raised bar before the findings per path.
    if (!critical.empty()) {
        std::ranges::sort(critical, plan_detail::Utf16Less{});
        suggestions.push_back(
            "UX 直結ドメイン (" + lapilli::text::js_join(critical, ", ") +
            ") に着地しています。画面遷移・入力・エラー表示のレビューと、テスト候補の提示を"
            "必須にしてください");
    }
    for (const auto& path : conformance->off_plan)
        suggestions.push_back("計画外: " + path +
                              " → どのドメインに入れるか決めて membership を足してください"
                              " (計画: " +
                              plan.task + ")");
    for (const auto& warning : plan.layer_warnings)
        suggestions.push_back("層間依存の事前警告: " + warning.from_item_id + " -> " +
                              warning.to_item_id + " — " + warning.reason);
    for (const auto& domain : conformance->undeclared_new_domains)
        suggestions.push_back("新規ドメイン \"" + domain +
                              "\" の spec/domains/*.domain.json が diff にありません。"
                              "同じ PR で宣言してください");
    GateResult out;
    out.gate = GateResult::Gate::PlanConformance;
    out.pass = conformance->pass;
    if (!suggestions.empty()) out.suggestion = lapilli::text::js_join(suggestions, "\n");
    return out;
}
} // namespace anatomia::supply
