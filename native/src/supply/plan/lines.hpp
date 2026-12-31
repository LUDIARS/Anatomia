#pragma once

#include "supply/plan/types.hpp"

#include <lapilli/json.hpp>

#include <string>
#include <vector>

// The parts of a line that the Markdown and OKF renderings of a plan share.
namespace anatomia::supply::lines {
[[nodiscard]] inline std::string same(const std::string& text) { return text; }
template <class T, class Render = decltype(same)>
[[nodiscard]] std::string join(const std::vector<T>& values, const Render& render = same) {
    std::string out;
    for (std::size_t at = 0; at < values.size(); ++at)
        out += (at == 0 ? "" : ", ") + render(values[at]);
    return out;
}
[[nodiscard]] inline std::string kind(const PlanDataDef& def) {
    return def.kind == PlanDataDef::Kind::Type ? "type" : "function";
}
[[nodiscard]] inline std::string exemplar(const PlanExemplar& value) {
    return value.path + ":" + value.name + " (被参照 " + std::to_string(value.references) + ")";
}
[[nodiscard]] inline std::string duplicate(const PlanDuplicate& value) {
    return value.path + ":" + value.name + " (" + lapilli::json::number_to_js_string(value.score) +
           ")";
}
[[nodiscard]] inline std::string membership(const PlanNewDomain& domain) {
    return join(domain.membership, [](const auto& row) { return row.path_pattern; });
}
[[nodiscard]] inline std::string warning(const PlanLayerWarning& value) {
    return value.from_item_id + " -> " + value.to_item_id + ": " + value.reason;
}
[[nodiscard]] inline std::string unresolved(const PlanUnresolved& value) {
    return "[" + (value.repo.empty() ? "?" : value.repo) + "] " + value.subject + " — " +
           value.reason;
}
[[nodiscard]] inline std::string source(const Plan& plan) {
    return plan.source == PlanSource::Llm ? "llm" : "deterministic";
}
} // namespace anatomia::supply::lines
