#include "supply/plan/layer_warnings.hpp"

#include "domains/program/layer_paths.hpp"
#include "domains/program/layer_policy.hpp"
#include "supply/plan/detail.hpp"

#include <map>

namespace anatomia::supply {
namespace {
std::string_view source_name(domains::LayerPolicy::Source source) {
    switch (source) {
        case domains::LayerPolicy::Source::DeclaredAllow: return "declared-allow";
        case domains::LayerPolicy::Source::DeclaredOrder: return "declared-order";
        case domains::LayerPolicy::Source::Builtin: return "builtin";
    }
    return {};
}

struct Placed {
    std::string id;
    std::optional<std::string> layer;
};

std::string undecided(const Placed& from, const Placed& to) {
    if (!from.layer && !to.layer) return "両 item の層が決まらないため層間依存を判定できません";
    return (from.layer ? to.id : from.id) + " の層が決まらないため層間依存を判定できません";
}
} // namespace

// Every planned path must agree. A majority would turn an ambiguity into a false verdict.
std::optional<std::string> item_layer(const domains::ProgramDomainConfig& config,
                                      const PlanItem& item) {
    std::optional<std::string> layer;
    for (const auto& path : item.planned_paths) {
        const auto found = plan_detail::require(domains::layer_of_path(config, path));
        if (!found || (layer && *layer != *found)) return std::nullopt;
        layer = found;
    }
    return layer;
}

PlanLayerAnalysis build_plan_layer_warnings(std::span<const PlanItem> items,
                                            const domains::ProgramDomainConfig& config) {
    const auto policy = domains::build_layer_policy(config);
    std::map<std::string, Placed> placed;
    for (const auto& item : items)
        placed.insert_or_assign(item.id, Placed{item.id, item_layer(config, item)});
    PlanLayerAnalysis out;
    for (const auto& item : items) {
        const auto& from = placed.at(item.id);
        for (const auto& target : item.depends_on) {
            const auto subject = item.id + " -> " + target;
            const auto found = placed.find(target);
            if (found == placed.end()) {
                out.unresolved.push_back({item.repo, subject, "依存先の plan item が存在しません"});
                continue;
            }
            const auto& to = found->second;
            if (!from.layer || !to.layer) {
                out.unresolved.push_back({item.repo, subject, undecided(from, to)});
            } else if (policy.allows(*from.layer, *to.layer) == false) {
                out.warnings.push_back(
                    {from.id, to.id, *from.layer, *to.layer,
                     "層 " + *from.layer + " から " + *to.layer + " への依存は層宣言 (" +
                         std::string{source_name(policy.source)} + ") が許していません"});
            }
        }
    }
    std::ranges::stable_sort(out.warnings, [](const auto& a, const auto& b) {
        const auto order = plan_detail::compare(a.from_item_id, b.from_item_id);
        return order != 0 ? order < 0 : plan_detail::compare(a.to_item_id, b.to_item_id) < 0;
    });
    std::ranges::stable_sort(out.unresolved, [](const auto& a, const auto& b) {
        return plan_detail::compare(a.subject, b.subject) < 0;
    });
    return out;
}
} // namespace anatomia::supply
