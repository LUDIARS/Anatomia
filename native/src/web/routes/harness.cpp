// @spec verify — 5 ゲート検証パイプライン
// @spec feature: context 供給（ContextBundle / landing / impact）
#include "cache/session_context.hpp"
#include "common/json_records.hpp"
#include "core/bundle.hpp"
#include "core/verdict.hpp"
#include "obs/vestigium.hpp"
#include "supply/verify_session.hpp"
#include "web/routes/app.hpp"

#include <lapilli/text.hpp>

#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>

namespace anatomia::web {
namespace {
using lapilli::Json;

std::optional<std::string> text_field(const Json& body, const char* key) {
    if (!body.is_object()) return std::nullopt;
    const auto found = body.find(key);
    if (found == body.end() || !found->is_string()) return std::nullopt;
    return found->get<std::string>();
}

Response unknown_project(const std::optional<std::string>& project) {
    return error_response("no such project \"" + project.value_or("") + "\"", 404);
}

// Hono answers a rejected handler with its default 500, as the server does for an exception.
template <class T>
const T& require(const supply::SupplyResult<T>& result) {
    if (!result) throw std::runtime_error(result.error().message);
    return *result;
}

// Only the outcome goes to the log, never the diff.
void log_verdict(const Verdict& verdict, const std::optional<std::string>& project,
                 const std::optional<std::string>& session) {
    Json failed = Json::array();
    for (const auto& gate : verdict.gates)
        if (!gate.pass) failed.push_back(records::name(gate.gate));
    Json fields = {{"project", project.value_or("")}};
    if (session) fields["session"] = *session;
    fields["pass"] = verdict.pass;
    fields["gates"] = verdict.gates.size();
    fields["failed"] = std::move(failed);
    obs::vg_write(verdict.pass ? "info" : "warn",
                  verdict.pass ? "anatomia verify pass" : "anatomia verify fail", fields);
}

Response verify(const RouteRequest& request, App& app) {
    const auto body = request.json();
    if (!body) return error_response("body must be JSON { diff, project? }", 400);
    if (body->is_null()) throw std::runtime_error("null request body");
    const auto diff = text_field(*body, "diff");
    if (!diff || lapilli::text::js_trim(*diff).empty())
        return error_response("missing 'diff' (non-empty string)", 400);
    const auto project = text_field(*body, "project");
    const auto ctx = app.source().resolve(project);
    if (!ctx) return unknown_project(project);
    const auto target = text_field(*body, "targetPath");
    const auto session = text_field(*body, "session");
    const auto shared = supply::shared_verify_session();
    const auto& clients = *require(shared);
    core::VerifyOptions options;
    options.providers = &clients.providers;
    options.card_cache = clients.card_cache.get();
    const auto result = cache::run_with_session(
        session, [&] { return core::build_verdict(**ctx, *diff, target, options); });
    const auto& verdict = require(result);
    log_verdict(verdict, project, session);
    return json_response(records::encode(verdict));
}

Response context(const RouteRequest& request, App& app) {
    const auto project = request.query("project");
    const auto session = request.query("session");
    core::BundleRequest wanted;
    wanted.task = request.query("task").value_or("analyze");
    const auto ctx = app.source().resolve(project);
    if (!ctx) return unknown_project(project);
    const auto result =
        cache::run_with_session(session, [&] { return core::build_context_bundle(**ctx, wanted); });
    const auto& bundle = require(result);
    Json fields = {{"project", project.value_or("")}, {"task", wanted.task}};
    if (session) fields["session"] = *session;
    fields["domains"] = bundle.existing_domains.size();
    fields["rules"] = bundle.applicable_rules.size();
    fields["exemplars"] = bundle.exemplars.size();
    obs::vg_write("info", "anatomia supply", fields);
    return json_response(records::encode(bundle));
}
} // namespace

std::span<const RouteHandler> harness_routes() {
    static constexpr std::array kRoutes{RouteHandler{"POST", "/api/verify", verify},
                                        RouteHandler{"GET", "/api/context", context}};
    return kRoutes;
}
} // namespace anatomia::web
