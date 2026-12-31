// The integral search over HTTP and the module partition it starts from.
#include "cache/session_context.hpp"
#include "common/js/object.hpp"
#include "core/analyze.hpp"
#include "integral/judge.hpp"
#include "integral/report_json.hpp"
#include "integral/request.hpp"
#include "integral/run.hpp"
#include "integral/scene.hpp"
#include "integral/search.hpp"
#include "modules/evaluate.hpp"
#include "modules/json.hpp"
#include "scenes/canonical.hpp"
#include "web/routes/knowledge.hpp"

#include <lapilli/text.hpp>

#include <array>
#include <stdexcept>
#include <variant>

namespace anatomia::web {
namespace {
using lapilli::Json;

// Resolved on the first judged request of a server.
struct JudgeState {
    std::optional<integral::ProviderJudge> judge;
};

const Json* field(const Json& value, std::string_view key) {
    return value.is_object() && value.contains(key) ? &value.at(key) : nullptr;
}

std::optional<std::string> text_field(const Json& value, std::string_view key) {
    const auto* found = field(value, key);
    if (!found || !found->is_string()) return std::nullopt;
    return found->get<std::string>();
}

// Built once per state of the sources and kept with the project's other artifacts.
project::ProjectResult<Json> module_evaluation(const App& app,
                                               std::optional<std::string_view> project) {
    return app.source().cached_artifact(
        project, "module-eval",
        [](const core::AnalysisContext& context) -> project::ProjectResult<Json> {
            const auto result =
                modules::evaluate_modules_from_graph(context.graph, context.functions);
            if (!result)
                return Unexpected{
                    project::ProjectError{std::string{modules::to_string(result.error())}}};
            return modules::evaluation_json(result->evaluation);
        });
}

// The scenes of a registered project, or the 409 response which explains why there are none.
std::variant<integral::SceneModel, Response> scenes_for(const App& app,
                                                        const std::string& project) {
    const auto unavailable = [](const std::string& reason) {
        return error_response("scene manifest unavailable: " + reason, 409);
    };
    auto service = detail::knowledge_service(*app.manager(), project);
    if (!service) return unavailable(service.error().message);
    const auto inspection = service->scenes().query();
    if (!inspection) return unavailable(inspection.error().message);
    if (inspection->stale)
        return json_response(
            {{"error", "scene manifest is stale"}, {"reasons", inspection->stale_reasons}}, 409);
    return scenes::scene_model_from_inspection(*inspection);
}

const integral::ProviderJudge& judge_of(App& app) {
    auto& state = app.state<JudgeState>();
    if (!state.judge) {
        auto resolved = integral::resolve_judge();
        if (!resolved) throw std::runtime_error(resolved.error().message);
        state.judge = std::move(*resolved);
    }
    return *state.judge;
}

integral::IntegralQuery query_of(const Json& body, std::string ref, integral::IntegralScope scope) {
    integral::IntegralQuery query;
    query.entry = {std::move(ref), scope};
    if (const auto* hint = field(body, "graph"); hint && !hint->is_null()) {
        auto parsed = integral::read_hint(*hint);
        if (!parsed) throw std::runtime_error("the graph hint is not iterable");
        query.graph = std::move(*parsed);
    }
    if (const auto* range = field(body, "range"); range && !range->is_null())
        query.range = integral::read_range(*range);
    return query;
}

Response search(const RouteRequest& request, App& app) {
    auto body = detail::json_body(request);
    if (!body)
        return error_response("body must be JSON { entry:{ref,scope}, range?, judge? }", 400);
    if (body->is_null()) throw std::runtime_error("cannot read properties of null");
    js::order_keys(*body);
    const auto* entry = field(*body, "entry");
    const auto ref = entry ? text_field(*entry, "ref") : std::nullopt;
    if (!ref || lapilli::text::js_trim(*ref).empty())
        return error_response("missing entry.ref (non-empty string)", 400);
    const auto scope = integral::scope_from(text_field(*entry, "scope").value_or(""));
    if (!scope)
        return error_response("entry.scope must be one of function | domain | scene", 400);

    const auto project = text_field(*body, "project");
    const auto context = app.source().resolve(project);
    if (!context)
        return error_response("no such project \"" + project.value_or("") + "\"", 404);
    const auto artifact = module_evaluation(app, project);
    if (!artifact) throw std::runtime_error(artifact.error().message);
    const auto evaluation = modules::read_evaluation(*artifact);
    if (!evaluation) throw std::runtime_error("the saved module evaluation is unreadable");
    const auto fingerprint = app.source().fingerprint(project);
    if (!fingerprint) throw std::runtime_error(fingerprint.error().message);

    auto scenes = integral::empty_scene_model();
    if (const auto registered = app.source().registered(project)) {
        auto found = scenes_for(app, registered->id);
        if (auto* refusal = std::get_if<Response>(&found)) return std::move(*refusal);
        scenes = std::get<integral::SceneModel>(std::move(found));
    }

    integral::RunIntegralOptions options;
    options.scenes = &scenes;
    options.module_eval = &*evaluation;
    options.fingerprint = *fingerprint;
    if (const auto* flag = field(*body, "judge"); flag && *flag == true) {
        const auto& judge = judge_of(app);
        options.llm = judge.ask;
        options.model_id = judge.model_id;
        options.cache = judge.cache.get();
    }
    const auto query = query_of(*body, *ref, *scope);
    const auto report = cache::run_with_session(text_field(*body, "session"), [&] {
        return integral::run_integral(integral::context_of(**context), query, options);
    });
    if (!report) throw std::runtime_error(std::string{integral::to_string(report.error())});
    return json_response(integral::report_json(*report));
}

Response project_modules(const RouteRequest& request, App& app) {
    const auto& id = request.param("id");
    const auto evaluation = module_evaluation(app, id);
    if (!evaluation) return error_response("no such project \"" + id + "\"", 404);
    return json_response(*evaluation);
}
} // namespace

std::span<const RouteHandler> integral_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"POST", "/api/integral", search},
        RouteHandler{"GET", "/api/projects/:id/modules", project_modules},
    };
    return kRoutes;
}
} // namespace anatomia::web
