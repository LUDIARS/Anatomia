#include "web/test_suggestions.hpp"

#include "augur/plan.hpp"
#include "core/analyze.hpp"
#include "domains/focused_testing/json.hpp"
#include "entrypoints/detect.hpp"
#include "knowledge/domain/ux_critical.hpp"
#include "screens/detect.hpp"
#include "supply/plan/ux_critical_bridge.hpp"
#include "web/focused_testing_input.hpp"
#include "web/routes/app.hpp"
#include "web/ux_critical_policies.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace anatomia::web {
namespace {
using domains::focused_testing::DomainFocusPolicy;
using lapilli::Json;
using Policies = std::optional<std::vector<DomainFocusPolicy>>;

constexpr std::array<std::string_view, 8> kObjectives{"new_feature", "bug_fix",     "regression",
                                                      "refactor",    "performance", "stability",
                                                      "security",    "unknown"};

// value?.[name], where a value without members has none.
const Json* member(const Json* value, std::string_view name) {
    if (!value || !value->is_object()) return nullptr;
    const auto found = value->find(name);
    return found == value->end() ? nullptr : &*found;
}

std::string trimmed(const Json* value) {
    return value && value->is_string() ? lapilli::text::js_trim(value->get<std::string>())
                                       : std::string{};
}

std::string joined(const std::vector<std::string>& names) {
    return lapilli::text::js_join(names, ", ");
}

Expected<Json, std::string> parse_objective(const Json& body) {
    const auto* objective = member(&body, "objective");
    const auto* kind = member(objective, "kind");
    const auto name = kind && kind->is_string() ? kind->get<std::string>() : "unknown";
    if (std::ranges::find(kObjectives, name) == kObjectives.end())
        return Unexpected("objective.kind must be one of " +
                          joined({kObjectives.begin(), kObjectives.end()}));
    const auto description = trimmed(member(objective, "description"));
    if (description.empty()) return Unexpected(std::string("objective.description is required"));
    Json result{{"kind", name}, {"description", description}};
    const auto outcome = trimmed(member(objective, "desiredOutcome"));
    if (!outcome.empty()) result["desiredOutcome"] = outcome;
    return result;
}

// The diff and at most 20 file names, or null when the caller named neither.
Json parse_change(const Json& body) {
    const auto* change = member(&body, "change");
    Json result;
    const auto* diff = member(change, "diff");
    if (!trimmed(diff).empty()) result["diff"] = *diff;
    const auto* files = member(change, "changedFiles");
    if (!files || !files->is_array()) return result;
    auto names = Json::array();
    for (const auto& file : *files) {
        auto name = trimmed(&file);
        if (!name.empty() && names.size() < 20) names.push_back(std::move(name));
    }
    if (!names.empty()) result["changedFiles"] = std::move(names);
    return result;
}

// Names of the analyzed domains that own what the user sees, from the approved knowledge log.
std::vector<std::string> ux_critical_domains(const project::Project& project,
                                             const core::AnalysisContext& ctx) {
    const auto screens = screens::detect_screens(ctx);
    if (!screens) throw std::runtime_error(std::string(to_string(screens.error())));
    const auto entries = entrypoints::detect_entry_points(ctx, {.screens = &*screens});
    if (!entries) throw std::runtime_error(entries.error().message);
    knowledge::UxCriticalSurface surface;
    for (const auto& entry : entries->entries) {
        if (std::ranges::find(entry.classes, entrypoints::EntryClass::Screen) !=
            entry.classes.end())
            surface.entry_code_symbol_ids.push_back(entry.id);
    }
    for (const auto& screen : screens->screens) surface.screen_files.push_back(screen.file);
    supply::UxCriticalBridgeInput input;
    input.repo_path = project.root_path;
    input.project_id = project.id;
    input.knowledge_write_root = project.knowledge_write_root;
    input.surface = &surface;
    if (ctx.domains) {
        for (const auto& detection : *ctx.domains) {
            auto& item = input.detections.emplace_back();
            item.domain = detection.domain;
            for (const auto& anchor : detection.implementors)
                item.implementors.push_back(anchor.value);
        }
    }
    auto names = supply::resolve_ux_critical_domain_names(input);
    if (!names) throw std::runtime_error(names.error().message);
    return std::move(*names);
}

struct Focus {
    std::optional<Json> facts;
    std::vector<std::string> notes;
};

// Domains the user sees are added even when the caller left them out. A repository without a
// knowledge log has nothing approved, so it is not analyzed for that.
Expected<Focus, std::string> focus(const Json& body, const std::string& id, App& app) {
    Policies requested;
    if (const auto* value = member(&body, "focusedTesting")) {
        auto parsed = parse_focused_testing_input(*value);
        if (!parsed) return Unexpected(parsed.error());
        requested = std::move(*parsed);
    }
    const auto registered = app.source().registered(id);
    bool approved = false;
    if (registered) {
        const auto log = supply::has_knowledge_log(registered->root_path, registered->id,
                                                   registered->knowledge_write_root);
        if (!log) throw std::runtime_error(log.error().message);
        approved = *log;
    }
    if (!requested && !approved) return Focus{};

    const auto ctx = app.source().resolve(id);
    if (!ctx) throw std::runtime_error(ctx.error().message);
    std::vector<std::string> critical;
    if (approved) critical = ux_critical_domains(*registered, **ctx);
    std::vector<std::string> analyzed;
    if ((*ctx)->domains)
        for (const auto& detection : *(*ctx)->domains) analyzed.push_back(detection.domain);
    const auto merged = with_ux_critical_policies(std::move(requested), critical, analyzed);
    Focus result;
    if (!merged.added.empty())
        result.notes.push_back("UX 直結ドメインを必須追加: " + joined(merged.added));
    if (!merged.raised.empty())
        result.notes.push_back("UX 直結ドメインの優先度を critical に引き上げ: " +
                               joined(merged.raised));
    if (!merged.policies) return result;
    const auto facts =
        domains::focused_testing::build_focused_testing_facts(**ctx, *merged.policies);
    if (!facts) return Unexpected(facts.error().message);
    result.facts = domains::focused_testing::to_json(*facts);
    return result;
}

Json plan_request(Json objective, const std::string& project, Json change,
                  const project::SummaryCounts& counts, const Focus& focus) {
    Json request{{"objective", std::move(objective)},
                 {"project",
                  {{"name", project},
                   {"language", "typescript"},
                   {"frameworks", {"hono"}},
                   {"testRunners", {"vitest"}},
                   {"packageManager", "npm"}}}};
    if (!change.is_null()) request["change"] = std::move(change);
    auto signals = Json::array();
    for (const auto& [name, value] :
         {std::pair{"anatomia.files", counts.files}, {"anatomia.functions", counts.functions}})
        signals.push_back({{"type", "custom"},
                           {"name", name},
                           {"value", value},
                           {"unit", "count"},
                           {"source", "Anatomia summary"}});
    request["runtimeSignals"] = std::move(signals);
    auto constraints =
        Json::array({{{"type", "policy"},
                      {"value", "Augur suggests tests only; execution remains outside Augur."}}});
    if (!focus.notes.empty())
        constraints.push_back({{"type", "policy"}, {"value", kUxCriticalConstraint}});
    request["constraints"] = std::move(constraints);
    if (focus.facts) request["focusedTesting"] = *focus.facts;
    return request;
}

Response refused(const augur::PlanError& error) {
    if (const auto* missing = std::get_if<augur::Unavailable>(&error))
        return json_response({{"error", "Augur is not available"},
                              {"augurDir", missing->augur_dir},
                              {"detail", missing->message}},
                             503);
    const auto& failed = std::get<augur::PlanFailed>(error);
    return json_response({{"error", failed.message},
                          {"augurDir", augur::resolve_augur_dir()},
                          {"exitCode", failed.exit_code ? Json(*failed.exit_code) : Json(nullptr)},
                          {"detail", failed.detail}},
                         502);
}

Response suggest(const RouteRequest& route, App& app) {
    const auto& id = route.param("id");
    const auto body = route.json();
    if (!body) return error_response("body must be JSON", 400);
    const auto counts = app.source().summary(id, true);
    if (!counts) return error_response("no such project \"" + id + "\"", 404);
    if (body->is_null()) throw std::runtime_error("cannot read properties of null");

    const auto projects = app.source().projects();
    const auto project = std::ranges::find(projects, id, &project::Project::id);
    auto objective = parse_objective(*body);
    if (!objective) return error_response(objective.error(), 400);
    const auto focused = focus(*body, id, app);
    if (!focused) return error_response(focused.error(), 400);
    const auto request =
        plan_request(std::move(*objective), project == projects.end() ? id : project->name,
                     parse_change(*body), *counts, *focused);

    const auto payload =
        augur::request_augur_plan(request, app.state<TestSuggestionState>().runner);
    if (!payload) return refused(payload.error());
    const auto given = [](const Json* value, Json fallback) {
        return value && !value->is_null() ? *value : std::move(fallback);
    };
    return json_response(
        {{"augurDir", augur::resolve_augur_dir()},
         {"request", request},
         {"summary", given(member(&*payload, "summary"), "")},
         {"suggestions",
          given(member(member(&*payload, "testPlan"), "suggestions"), Json::array())},
         {"fixPolicy", given(member(&*payload, "fixPolicy"), nullptr)},
         {"evidence", given(member(&*payload, "evidence"), Json::array())},
         {"focusedTesting", focused->facts.value_or(nullptr)},
         {"uxCriticalNotes", focused->notes}});
}

constexpr std::array kRoutes{RouteHandler{"POST", "/api/projects/:id/test-suggestions", suggest}};
} // namespace

std::span<const RouteHandler> test_suggestions_routes() { return kRoutes; }
} // namespace anatomia::web
