#include "domains/retune/screens.hpp"

#include "common/js/text.hpp"
#include "domains/retune/artifacts.hpp"
#include "domains/retune/taxonomy_ops.hpp"
#include "screens/detect.hpp"
#include "screens/types.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <exception>
#include <map>
#include <utility>

namespace anatomia::domains::retune {
namespace {
using screens::ScreenNode;
using Group = std::vector<const ScreenNode*>;

// Keep the wire spellings of the published ScreenGraph enums.
std::string_view stack(const ScreenNode& screen) {
    constexpr std::array kNames{"web", "unity", "native"};
    return kNames.at(static_cast<std::size_t>(screen.stack));
}
std::string_view kind(const ScreenNode& screen) {
    constexpr std::array kNames{"page", "view", "panel", "dialog", "menu", "hud", "scene"};
    return kNames.at(static_cast<std::size_t>(screen.kind));
}

ModulePlan module_for(const std::string& key, const Group& group) {
    constexpr std::size_t kSample = 6;
    std::vector<std::string> paths;
    std::vector<std::string> names;
    for (const auto* screen : group) {
        paths.push_back(escape_regex(screen->file) + "$");
        if (names.size() < kSample) names.push_back(screen->name);
    }
    std::ranges::sort(paths, lapilli::text::JsLess{});
    paths.erase(std::unique(paths.begin(), paths.end()), paths.end());
    const auto description = std::to_string(group.size()) + " " + key +
                             " 画面: " + lapilli::text::js_join(names, ", ") +
                             (group.size() > kSample ? " …" : "");
    return {kebab("screens-" + key), description, std::move(paths), std::nullopt};
}

Json encode_screen(const ScreenNode& screen) {
    Json row{{"name", screen.name},
             {"file", screen.file},
             {"line", screen.line},
             {"kind", kind(screen)},
             {"stack", stack(screen)}};
    if (screen.route) row["route"] = *screen.route;
    row["contains"] = screen.contains;
    if (screen.contains_qualified) row["containsQualified"] = *screen.contains_qualified;
    row["navigatesTo"] = screen.navigates_to;
    row["reason"] = screen.reason;
    row["domains"] = screen.domains;
    return row;
}

Json counts(const lapilli::OrderedMap<std::string, std::size_t>& values) {
    auto obj = Json::object();
    for (const auto& [name, total] : values) obj[name] = total;
    return obj;
}
} // namespace

std::optional<DomainPlan> screens_to_domain_plan(const screens::ScreenGraph& graph) {
    const auto earlier = [](const std::string& a, const std::string& b) {
        const auto cmp = js::locale_compare(a, b);
        return cmp ? *cmp < 0 : a < b;
    };
    std::map<std::string, Group, decltype(earlier)> groups(earlier);
    for (const auto& screen : graph.screens) {
        if (screen.file.empty()) continue;
        groups[std::string(stack(screen)) + "-" + std::string(kind(screen))].push_back(&screen);
    }
    if (groups.empty()) return std::nullopt;
    DomainPlan plan{std::string(kScreenDomainName),
                    "自動学習した画面構成（UI screens）: " + std::to_string(graph.summary.total) +
                        " 画面 / " + std::to_string(graph.summary.edges) + " 構成・遷移エッジ。",
                    {}};
    for (const auto& [key, group] : groups) plan.modules.push_back(module_for(key, group));
    return plan;
}

// Preserve detector order and emit route, containment and navigation only when present.
std::vector<std::string> summarize_screens(const screens::ScreenGraph& graph, std::size_t limit) {
    std::vector<std::string> lines;
    for (const auto& screen : graph.screens) {
        if (lines.size() == limit) break;
        auto line = "- " + screen.name + " [" + std::string(stack(screen)) + "/" +
                    std::string(kind(screen)) + "]";
        if (screen.route && !screen.route->empty()) line += " " + *screen.route;
        if (!screen.contains.empty())
            line += " contains:[" + lapilli::text::js_join(screen.contains, ", ") + "]";
        if (!screen.navigates_to.empty())
            line += " →[" + lapilli::text::js_join(screen.navigates_to, ", ") + "]";
        lines.push_back(std::move(line));
    }
    return lines;
}

Expected<ScreenPlan, RetuneDiagnostic> detect_screen_plan(const core::AnalysisContext& ctx) {
    auto graph = screens::detect_screens(ctx);
    if (!graph)
        return Unexpected(RetuneDiagnostic{RetuneError::Analysis,
                                           std::string(screens::to_string(graph.error()))});
    ScreenPlan result{std::make_shared<const screens::ScreenGraph>(std::move(*graph)), {}};
    result.plan = screens_to_domain_plan(*result.graph);
    return result;
}

Expected<std::string, RetuneDiagnostic> persist_screen_graph(std::string_view repo_path,
                                                             std::string_view project,
                                                             const screens::ScreenGraph& graph) {
    try {
        const auto name = std::string(project) + ".screens.json";
        const auto dest = detail::child(detail::directory(repo_path, "spec/data"), name);
        auto rows = Json::array();
        for (const auto& screen : graph.screens) rows.push_back(encode_screen(screen));
        const auto& summary = graph.summary;
        Json totals{{"total", summary.total},
                    {"byStack", counts(summary.by_stack)},
                    {"byKind", counts(summary.by_kind)},
                    {"edges", summary.edges}};
        detail::write_json(dest, {{"screens", std::move(rows)}, {"summary", std::move(totals)}});
        return "spec/data/" + name;
    } catch (const std::exception& error) {
        return Unexpected(RetuneDiagnostic{RetuneError::FileSystem, error.what()});
    }
}

} // namespace anatomia::domains::retune
