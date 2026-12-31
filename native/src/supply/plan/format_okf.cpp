#include "supply/plan/format_okf.hpp"

#include "supply/plan/detail.hpp"
#include "supply/plan/lines.hpp"

#include <lapilli/text.hpp>

namespace anatomia::supply {
namespace {
// Quote a scalar that YAML would read as something else. A task is free text, and one with a
// colon in it must not turn into a mapping.
std::string yaml_scalar(std::string_view value) {
    std::string flat;
    for (const char c : value) {
        const bool line_break = c == '\n' || c == '\r';
        if (!line_break)
            flat += c;
        else if (flat.empty() || !flat.ends_with('\n'))
            flat += '\n';
    }
    std::ranges::replace(flat, '\n', ' ');
    flat = lapilli::text::js_trim(flat);
    if (flat.empty()) return "\"\"";
    // js_trim() leaves no leading space. A colon is an indicator only after the first character.
    constexpr std::string_view kIndicators = "#&*!|>%@`{}[],'\"-";
    const auto units = lapilli::text::to_utf16(flat);
    const bool mapping =
        units.front() == u':' && units.size() > 1 && map::detail::is_space(units[1]);
    if (kIndicators.find(flat.front()) == kIndicators.npos &&
        flat.find_first_of(":#", 1) == flat.npos && !mapping)
        return flat;
    std::string out = "\"";
    for (const char c : flat) {
        if (c == '\\' || c == '"') out += '\\';
        out += c;
    }
    return out + "\"";
}

void append_item(std::string& out, const PlanItem& item) {
    const auto add = [&](const std::string& line) { out += line + "\n"; };
    add("## " + item.repo + " / " + item.domain + " (" +
        (item.status == PlanStatus::New ? "新規" : "既存") + ")\n");
    add("- id: " + item.id);
    if (!item.depends_on.empty()) add("- 依存: " + lines::join(item.depends_on));
    add("- 責務: " + item.responsibility);
    if (item.ux_critical)
        add("- UX 直結ドメイン: レビュー観点は画面遷移・入力・エラー表示。"
            "テスト候補の提示を必須とする");
    if (!item.layer.value_or("").empty()) add("- layer: " + *item.layer);
    if (!item.planned_paths.empty()) add("- 予定パス: " + lines::join(item.planned_paths));
    if (!item.needed_types.empty()) add("- 必要な型: " + lines::join(item.needed_types));
    if (item.new_domain) {
        add("- 新規ドメイン説明 (LLM 下書き — 要人間レビュー): " + item.new_domain->description);
        const auto membership = lines::membership(*item.new_domain);
        add("- membership: " + (membership.empty() ? "(未提案)" : membership));
    }
    if (!item.data_defs.empty()) add("- データ定義:");
    for (const auto& def : item.data_defs)
        add("  - " + def.name + " (" + lines::kind(def) + ") — " + def.path);
    if (item.exemplar) add("- 手本: " + lines::exemplar(*item.exemplar));
    if (!item.duplicates.empty()) add("- 重複候補:");
    for (const auto& entry : item.duplicates) add("  - " + lines::duplicate(entry));
    out += "\n";
}

std::string frontmatter(const Plan& plan) {
    std::vector<std::string> tags;
    for (const auto& item : plan.items) (void)plan_detail::add_unique(tags, item.domain);
    std::ranges::sort(tags, plan_detail::Utf16Less{});
    auto out =
        "---\ntitle: " + yaml_scalar("ドメイン計画: " + plan.task) + "\ntype: plan\nservice: " +
        yaml_scalar(plan.repos.empty() ? "unknown" : plan.repos.front()) +
        "\ndomain: " + yaml_scalar(plan.items.empty() ? "unassigned" : plan.items.front().domain) +
        "\nstatus: draft\ntags:\n  - domain-plan\n";
    for (const auto& tag : tags) out += "  - " + yaml_scalar(tag) + "\n";
    // The timestamp is quoted, since YAML would read it as its own type.
    out += "x-anatomia:\n  kind: domain-plan\n  taskHash: " + plan.task_hash +
           "\n  source: " + lines::source(plan) + "\n  generatedAt: \"" + plan.generated_at +
           "\"\n  repos:\n";
    for (const auto& repo : plan.repos) out += "    - " + yaml_scalar(repo) + "\n";
    return out + "---\n\n";
}
} // namespace

std::string format_plan_okf(const Plan& plan) {
    auto out = frontmatter(plan) + "# ドメイン計画: " + plan.task + "\n\n";
    const auto section = [&](std::string_view title, const auto& entries, const auto& render) {
        if (entries.empty()) return;
        out.append("## ").append(title).append("\n\n");
        for (const auto& entry : entries) out += "- " + render(entry) + "\n";
        out += "\n";
    };
    if (plan.items.empty()) out += "着地ドメインを特定できませんでした。\n";
    for (const auto& item : plan.items) append_item(out, item);
    section("層間依存の警告", plan.layer_warnings, lines::warning);
    section("紐付け不能", plan.unresolved, lines::unresolved);
    section("人間への質問 (回答を待たずに実装してよい)", plan.questions, lines::same);
    section("備考", plan.notes, lines::same);
    // The lines are joined, not terminated.
    out.pop_back();
    return out;
}
} // namespace anatomia::supply
