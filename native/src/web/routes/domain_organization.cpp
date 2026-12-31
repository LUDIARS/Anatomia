// @implements SPEC-knowledge-adapter-migration
#include "knowledge/json.hpp"
#include "knowledge/requests.hpp"
#include "web/routes/knowledge.hpp"
#include "web/routes/knowledge_pages.hpp"

#include <array>
#include <functional>

namespace anatomia::web {
namespace {
using detail::KnowledgeResult;
using knowledge::DomainKnowledgeApplication;
using knowledge::KnowledgeApplicationService;
using lapilli::Json;

int error_status(const knowledge::KnowledgeFailure& failure) {
    if (detail::names_unknown_project(failure.message)) return 404;
    const bool conflict = failure.conflict || detail::mentions(failure.message, "conflict") ||
                          detail::mentions(failure.message, "stale") ||
                          detail::mentions(failure.message, "already approved");
    return conflict ? 409 : 400;
}

Response respond(const KnowledgeResult<Json>& result) {
    if (result) return json_response(*result);
    return error_response(result.error().message, error_status(result.error()));
}

template <class T>
KnowledgeResult<Json> encoded(const KnowledgeResult<T>& result) {
    if (!result) return Unexpected{result.error()};
    return knowledge::encode(*result);
}

using ServiceCall = KnowledgeResult<Json> (*)(KnowledgeApplicationService&);
KnowledgeResult<Json> call(const RouteRequest& request, App& app, ServiceCall run) {
    auto service = detail::knowledge_service(*app.manager(), request.param("id"));
    if (!service) return Unexpected{service.error()};
    return run(*service);
}

Response manager_required() { return error_response(detail::kManagerRequired, 501); }

Response page(const RouteRequest& request, App&) {
    return html_response(domain_organization_page(request.param("id")));
}

template <ServiceCall Run>
Response service_route(const RouteRequest& request, App& app) {
    if (!app.manager()) return manager_required();
    return respond(call(request, app, Run));
}

KnowledgeResult<Json> organization(KnowledgeApplicationService& service) {
    return encoded(service.domains().query());
}
KnowledgeResult<Json> status(KnowledgeApplicationService& service) {
    return encoded(service.status());
}
KnowledgeResult<Json> migration_plan(KnowledgeApplicationService& service) {
    return encoded(service.plan_legacy_migration());
}
KnowledgeResult<Json> spec_proposals(KnowledgeApplicationService& service) {
    return encoded(service.domains().propose_from_spec());
}

// Only the reviewed fingerprint and head are accepted, because the plan itself is recomputed.
KnowledgeResult<knowledge::LegacyMigrationApplyRequest> migration_request(const Json& body) {
    const auto plan = detail::has_field(body, "plan");
    if (!plan) return Unexpected{plan.error()};
    if (*plan)
        return Unexpected{detail::bad_request(
            "migration plan is server-generated; submit only its reviewed fingerprint and head")};
    if (!body.is_object() || !body.contains("expectedSourceFingerprint") ||
        !body.at("expectedSourceFingerprint").is_string() || !body.contains("expectedHead"))
        return Unexpected{
            detail::bad_request("expectedSourceFingerprint and expectedHead are required")};
    const auto& head = body.at("expectedHead");
    if (!head.is_null() && !head.is_string())
        return Unexpected{detail::bad_request("expectedHead must be a string or null")};
    knowledge::LegacyMigrationApplyRequest request;
    request.confirm_apply = body.contains("confirmApply") && body.at("confirmApply") == true;
    request.expected_source_fingerprint = body.at("expectedSourceFingerprint").get<std::string>();
    if (head.is_string()) request.expected_head = head.get<std::string>();
    return request;
}

KnowledgeResult<Json> apply_migration(const RouteRequest& request, App& app) {
    auto service = detail::knowledge_service(*app.manager(), request.param("id"));
    if (!service) return Unexpected{service.error()};
    const auto body = detail::json_body(request);
    if (!body) return Unexpected{body.error()};
    const auto approved = migration_request(*body);
    if (!approved) return Unexpected{approved.error()};
    return encoded(service->apply_legacy_migration(*approved));
}

using BodyCall = KnowledgeResult<Json> (*)(const Json&, const RouteRequest&, App&);
template <BodyCall Run>
KnowledgeResult<Json> with_body(const RouteRequest& request, App& app) {
    const auto body = detail::json_body(request);
    if (!body) return Unexpected{body.error()};
    return Run(*body, request, app);
}

using RequestCall = KnowledgeResult<Json> (*)(const RouteRequest&, App&);
template <RequestCall Run>
Response request_route(const RouteRequest& request, App& app) {
    if (!app.manager()) return manager_required();
    return respond(Run(request, app));
}

bool falsy(const Json* value) {
    return !value || value->is_null() || *value == "" || *value == false ||
           (value->is_number() && value->get<double>() == 0);
}

KnowledgeResult<Json> assignment(const Json& body, const RouteRequest& request, App& app) {
    const auto anchor = detail::body_field(body, "anchorId");
    if (!anchor) return Unexpected{anchor.error()};
    const auto domain = detail::body_field(body, "domainId");
    if (!domain) return Unexpected{domain.error()};
    if (falsy(*anchor) || falsy(*domain))
        return Unexpected{detail::bad_request("anchorId and domainId are required")};
    auto service = detail::knowledge_service(*app.manager(), request.param("id"));
    if (!service) return Unexpected{service.error()};
    const auto text = [](const Json& value) {
        return value.is_string() ? value.get<std::string>() : lapilli::json::stringify(value);
    };
    return encoded(service->domains().propose_assignment(text(**anchor), text(**domain)));
}

KnowledgeResult<Json> reconciliation(const Json& body, const RouteRequest& request, App& app) {
    const auto inputs = detail::body_field(body, "inputs");
    if (!inputs) return Unexpected{inputs.error()};
    if (!*inputs || !(*inputs)->is_array())
        return Unexpected{detail::bad_request("inputs must be an array")};
    auto service = detail::knowledge_service(*app.manager(), request.param("id"));
    if (!service) return Unexpected{service.error()};
    const auto rows = knowledge::decode_drift_inputs(**inputs);
    if (!rows) return Unexpected{rows.error()};
    return encoded(service->domains().propose_reconciliation(*rows));
}

KnowledgeResult<Json> review_notes(const Json& body, const RouteRequest& request, App& app) {
    const auto notes = detail::body_field(body, "notes");
    if (!notes) return Unexpected{notes.error()};
    if (!*notes || !(*notes)->is_array() || (*notes)->empty())
        return Unexpected{detail::bad_request("notes must be a non-empty array")};
    auto service = detail::knowledge_service(*app.manager(), request.param("id"));
    if (!service) return Unexpected{service.error()};
    return encoded(service->domains().propose_from_review_notes(**notes));
}

template <auto Decode, auto Apply>
KnowledgeResult<Json> gate(const Json& body, const RouteRequest& request, App& app) {
    auto service = detail::knowledge_service(*app.manager(), request.param("id"));
    if (!service) return Unexpected{service.error()};
    const auto approval = Decode(body);
    if (!approval) return Unexpected{approval.error()};
    return encoded((service->domains().*Apply)(*approval));
}

constexpr auto kGateA = gate<knowledge::decode_gate_a, &DomainKnowledgeApplication::gate_a>;
constexpr auto kGateB = gate<knowledge::decode_gate_b, &DomainKnowledgeApplication::gate_b>;
constexpr auto kGateC = gate<knowledge::decode_gate_c, &DomainKnowledgeApplication::gate_c>;
} // namespace

std::span<const RouteHandler> domain_organization_routes() {
    static constexpr std::array kRoutes{
        RouteHandler{"GET", "/domain-organization/:id", page, true},
        RouteHandler{"GET", "/api/projects/:id/domain-organization", service_route<organization>},
        RouteHandler{"GET", "/api/projects/:id/knowledge/status", service_route<status>},
        RouteHandler{"POST", "/api/projects/:id/knowledge/migration/plan",
                     service_route<migration_plan>},
        RouteHandler{"POST", "/api/projects/:id/knowledge/migration/apply",
                     request_route<apply_migration>},
        RouteHandler{"POST", "/api/projects/:id/domain-organization/proposals/spec",
                     service_route<spec_proposals>},
        RouteHandler{"POST", "/api/projects/:id/domain-organization/proposals/assignment",
                     request_route<with_body<assignment>>},
        RouteHandler{"POST", "/api/projects/:id/domain-organization/proposals/reconciliation",
                     request_route<with_body<reconciliation>>},
        RouteHandler{"POST", "/api/projects/:id/domain-organization/proposals/review-notes",
                     request_route<with_body<review_notes>>},
        RouteHandler{"POST", "/api/projects/:id/domain-organization/gate-a",
                     request_route<with_body<kGateA>>},
        RouteHandler{"POST", "/api/projects/:id/domain-organization/gate-b",
                     request_route<with_body<kGateB>>},
        RouteHandler{"POST", "/api/projects/:id/domain-organization/gate-c",
                     request_route<with_body<kGateC>>},
    };
    return kRoutes;
}
} // namespace anatomia::web
