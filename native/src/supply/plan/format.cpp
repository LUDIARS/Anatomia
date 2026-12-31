#include "supply/plan/format.hpp"

#include "supply/plan/lines.hpp"

namespace anatomia::supply {
namespace {
void append_item(std::string& out, const PlanItem& item, std::size_t ordinal) {
    const auto add = [&](const std::string& line) { out += "\n       " + line; };
    out += "\n  " + std::to_string(ordinal) + ". " + item.repo + "/" + item.domain + "\t[" +
           (item.status == PlanStatus::New ? "新規" : "既存") + "]";
    if (!item.layer.value_or("").empty()) out += " layer=" + *item.layer;
    if (item.ux_critical) out += "  [UX 直結]";
    out += "  " + item.responsibility;
    add("id: " + item.id +
        (item.depends_on.empty() ? "" : " / 依存: " + lines::join(item.depends_on)));
    if (item.ux_critical) add("レビュー観点: 画面遷移・入力・エラー表示 (テスト候補は必須)");
    if (!item.planned_paths.empty()) add("予定パス: " + lines::join(item.planned_paths));
    if (!item.needed_types.empty()) add("必要な型: " + lines::join(item.needed_types));
    if (!item.data_defs.empty())
        add("データ定義: " + lines::join(item.data_defs, [](const PlanDataDef& def) {
                return def.name + " (" + lines::kind(def) + ", " + def.path + ")";
            }));
    if (item.exemplar) add("手本: " + lines::exemplar(*item.exemplar));
    add("重複候補: " +
        (item.duplicates.empty() ? "なし" : lines::join(item.duplicates, lines::duplicate)));
    if (!item.new_domain) return;
    add("新規ドメイン定義案 (LLM 下書き — 要人間レビュー): " + item.new_domain->description);
    const auto membership = lines::membership(*item.new_domain);
    add("membership: " + (membership.empty() ? "(未提案 — 人間が決める)" : membership));
}
} // namespace

std::string format_plan(const Plan& plan) {
    auto out = "ドメイン計画: " + plan.task;
    const auto section = [&](std::string_view title, const auto& entries, const auto& render) {
        if (entries.empty()) return;
        out.append("\n  ").append(title);
        for (const auto& entry : entries) out += "\n    - " + render(entry);
    };
    if (plan.items.empty()) out += "\n  (着地ドメインを特定できませんでした)";
    std::string added;
    for (std::size_t at = 0; at < plan.items.size(); ++at) {
        const auto& item = plan.items[at];
        append_item(out, item, at + 1);
        if (item.status != PlanStatus::New) continue;
        added.append(added.empty() ? "" : ", ").append(item.repo + "/" + item.domain);
    }
    out += "\n  新規ドメイン: " + (added.empty() ? "なし" : added);
    section("層間依存の警告 (書く前の注意 — plan は gate ではありません):", plan.layer_warnings,
            lines::warning);
    section("紐付け不能:", plan.unresolved, lines::unresolved);
    section("人間への質問:", plan.questions, lines::same);
    section("備考:", plan.notes, lines::same);
    return out + "\n  (source: " + lines::source(plan) + " / hash: " + plan.task_hash + ")";
}
} // namespace anatomia::supply
