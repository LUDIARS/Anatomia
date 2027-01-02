#include "contracts/checks.hpp"
#include "contracts/runtime.hpp"
#include "core/analyze.hpp"
#include "web/routes/app.hpp"
#include "web/source_view_candidates.hpp"
#include "web/source_view_content.hpp"
#include "web/source_view_launch.hpp"
#include "web/source_view_request.hpp"
#include "web/source_view_target.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::web {
namespace {
using Json = lapilli::Json;

Json refusal(const SourceViewFailure& failure) {
    return {{"ok", false}, {"reason", failure.reason}, {"message", failure.message}};
}

Json unknown_project(const RouteRequest& request) {
    return refusal(
        {"unknown-project", "プロジェクト \"" + request.param("id") + "\" がありません。"});
}

template <class T>
Json nullable(const std::optional<T>& value) {
    return value ? Json(*value) : Json(nullptr);
}

LaunchOrigin classify(const lapilli::http::ServerRequest& request, App& app) {
    static const contracts::ContractSpec kSpec{"C-2", "bf8a54ef",
                                               "src/adapters/web/source-view-request.ts:25"};
    return contracts::contract(
        app.state<contracts::ContractLog>(), kSpec,
        [&] { return classify_launch_request(request); },
        [&](LaunchOrigin origin) {
            return contracts::launch_host(origin == LaunchOrigin::Local,
                                          request.header("host").value_or(""));
        });
}

SourceViewResult<SourceTarget> resolve_target(App& app, const core::AnalysisContext& ctx,
                                              std::optional<std::string_view> file,
                                              std::optional<double> line) {
    static const contracts::ContractSpec kSpec{"C-1", "2aad18c4",
                                               "src/adapters/web/source-view-target.ts:79"};
    std::vector<std::string> analyzed;
    for (const auto& entry : ctx.files) analyzed.push_back(entry.path);
    const SourceTargetRequest request{
        .repo_path = ctx.repo_path,
        .analyzed_files = analyzed,
        .file = file,
        .line = line,
        .analyzed_content_hash = file ? analyzed_content_hash(ctx, *file) : std::nullopt};
    return contracts::contract(
        app.state<contracts::ContractLog>(), kSpec, [&] { return resolve_source_target(request); },
        [&](const SourceViewResult<SourceTarget>& result) {
            return contracts::source_target(result.has_value(),
                                            result ? std::string_view{} : result.error().reason,
                                            ctx.repo_path, analyzed, file.value_or(""));
        });
}

Response candidates(const RouteRequest& request, App& app) {
    const auto domain = lapilli::text::js_trim(request.query("domain").value_or(""));
    if (domain.empty())
        return json_response(refusal({"invalid-request", "domain を指定してください。"}), 400);
    const auto ctx = app.source().resolve(request.param("id"));
    if (!ctx) return json_response(unknown_project(request), 404);
    const auto found = source_view_candidates(**ctx, domain);
    if (!found) return json_response(refusal(found.error()), 404);
    Json rows = Json::array();
    for (const auto& candidate : *found) {
        rows.push_back({{"anchor", candidate.anchor.value},
                        {"name", candidate.name},
                        {"enclosingType", nullable(candidate.enclosing_type)},
                        {"file", candidate.file},
                        {"line", candidate.line}});
    }
    return json_response({{"ok", true}, {"domain", domain}, {"candidates", std::move(rows)}});
}

Json partner_rows(const std::vector<SourcePartner>& partners) {
    Json rows = Json::array();
    for (const auto& partner : partners) {
        rows.push_back({{"anchor", partner.anchor.value},
                        {"name", partner.name},
                        {"file", partner.file},
                        {"line", partner.line}});
    }
    return rows;
}

Json enclosing_json(const std::optional<EnclosingSource>& enclosing) {
    if (!enclosing) return nullptr;
    return {{"anchor", enclosing->anchor.value},
            {"name", enclosing->name},
            {"enclosingType", nullable(enclosing->enclosing_type)},
            {"startLine", enclosing->start_line},
            {"endLine", enclosing->end_line},
            {"callers", partner_rows(enclosing->callers)},
            {"callees", partner_rows(enclosing->callees)},
            {"truncated", enclosing->truncated}};
}

Response content(const RouteRequest& request, App& app) {
    const auto file = request.query("file").value_or("");
    const auto line = lapilli::js_math::js_to_number(request.query("line").value_or("1"));
    const auto ctx = app.source().resolve(request.param("id"));
    if (!ctx) return json_response(unknown_project(request), 404);
    const auto refused = [&](const SourceViewFailure& failure) {
        auto body = refusal(failure);
        body["file"] = file;
        body["line"] = line;
        return json_response(body, 422);
    };
    const auto target = resolve_target(app, **ctx, file, line);
    if (!target) return refused(target.error());
    const auto view = build_source_view_content(**ctx, *target);
    if (!view) return refused(view.error());
    return json_response({{"ok", true},
                          {"file", target->file},
                          {"line", target->line},
                          {"lineCount", target->line_count},
                          {"stale", target->stale},
                          {"start", view->start},
                          {"lines", view->lines},
                          {"enclosing", enclosing_json(view->enclosing)}});
}

Response status(const RouteRequest& request, App& app) {
    const auto config = load_source_viewer_config(app.state<SourceViewerHost>().environment());
    const auto where = classify(request.http, app);
    Json body{{"configured", config.has_value()}, {"local", where == LaunchOrigin::Local}};
    if (!config)
        body["message"] = config.error().message;
    else if (where != LaunchOrigin::Local)
        body["message"] = remote_launch_message(where);
    return json_response(body);
}

// The members of a request body. Other JSON values have none, as in JavaScript.
const Json* member(const Json& body, std::string_view name) {
    if (!body.is_object()) return nullptr;
    const auto found = body.find(name);
    return found == body.end() ? nullptr : &*found;
}

// Name the file and line in every answer so the user can still find the code.
Response located(Json body, const SourceTarget& target, int status) {
    body["file"] = target.file;
    body["line"] = target.line;
    return json_response(body, status);
}

Response launch(const RouteRequest& request, App& app) {
    if (auto refused =
            launch_refusal(request.http, [&](const auto& http) { return classify(http, app); }))
        return std::move(*refused);
    const auto body = request.json().value_or(Json::object());
    const auto* file = member(body, "file");
    const auto* line = member(body, "line");
    std::optional<std::string> file_name;
    std::optional<double> line_number;
    if (file && file->is_string()) file_name = file->get<std::string>();
    if (line && line->is_number()) line_number = lapilli::json::js_number_value(*line);
    const auto echoed = [&](Json answer, int code) {
        if (file_name) answer["file"] = *file_name;
        if (line_number) answer["line"] = *line_number;
        return json_response(answer, code);
    };

    const auto ctx = app.source().resolve(request.param("id"));
    if (!ctx) return echoed(unknown_project(request), 404);
    const auto target = resolve_target(app, **ctx, file_name, line_number);
    if (!target) return echoed(refusal(target.error()), 422);
    const auto* accept = member(body, "acceptStale");
    if (target->stale && !(accept && accept->is_boolean() && accept->get<bool>())) {
        return located(refusal({"stale",
                                "解析後にファイルが変更されています。現在の内容のまま開くか、"
                                "再解析してから選び直してください。"}),
                       *target, 409);
    }
    const auto& host = app.state<SourceViewerHost>();
    const auto config = load_source_viewer_config(host.environment());
    if (!config) return located(refusal(config.error()), *target, 503);
    const auto launched = launch_source_viewer(*config, *target, host.start);
    if (!launched) return located(refusal(launched.error()), *target, 500);
    return json_response(
        {{"ok", true}, {"file", target->file}, {"line", target->line}, {"stale", target->stale}});
}

constexpr std::array kRoutes{
    RouteHandler{"GET", "/api/projects/:id/source-view/candidates", candidates},
    RouteHandler{"GET", "/api/projects/:id/source-view/content", content},
    RouteHandler{"GET", "/api/projects/:id/source-view/status", status},
    RouteHandler{"POST", "/api/projects/:id/source-view/launch", launch}};
} // namespace

std::span<const RouteHandler> source_view_routes() { return kRoutes; }
} // namespace anatomia::web
