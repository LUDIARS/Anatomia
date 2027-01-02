#include "cache/store.hpp"
#include "core/analyze.hpp"
#include "domains/authoring/json.hpp"
#include "domains/authoring/store.hpp"
#include "domains/discovery/investigate_orphans.hpp"
#include "domains/discovery/json.hpp"
#include "domains/workflow/apply_approved.hpp"
#include "domains/workflow/gate_a_approval.hpp"
#include "domains/workflow/json.hpp"
#include "domains/workflow/orphan_proposals.hpp"
#include "modules/types.hpp"
#include "project/cache.hpp"
#include "project/map_sources.hpp"
#include "project/paths.hpp"
#include "project/registry.hpp"
#include "providers/index.hpp"
#include "spec/parse.hpp"
#include "web/flow_draft.hpp"
#include "web/flow_input.hpp"
#include "web/routes/app.hpp"

#include <lapilli/process.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace anatomia::web {
namespace {
using domains::discovery::OrphanInvestigation;
using lapilli::Json;
using project::Project;
using project::ProjectManager;
template <class T>
using Workflow = domains::WorkflowResult<T>;

// The dependencies createApp() resolves once from the server's environment.
std::shared_ptr<FlowServices> resolve_services() {
    const auto env = lapilli::process::current_environment();
    const auto setting = [&](std::string_view name) {
        return lapilli::process::env_get(env, name).value_or("");
    };
    auto config = providers::env_config();
    if (!config) throw std::runtime_error(config.error().message);
    const auto model = setting("ANATOMIA_RETUNE_MODEL");
    config->llm_model = model.empty() ? "sonnet" : model;
    auto resolved = providers::resolve_providers(*config);
    if (!resolved) throw std::runtime_error(resolved.error().message);
    auto result = std::make_shared<FlowServices>();
    result->draft_model_id = resolved->llm_model_id;
    if (resolved->llm && resolved->llm_model_id != "stub-llm") {
        result->draft_llm =
            [llm = std::move(resolved->llm)](
                std::string_view prompt) -> Expected<std::string, domains::DomainDiagnostic> {
            auto reply = llm(prompt);
            if (reply) return std::move(*reply);
            return Unexpected(domains::DomainDiagnostic{domains::DomainError::CompletionFailed,
                                                        reply.error().message});
        };
    }
    result->draft_cache = cache::resolve_cache_store();
    result->orphan_proposal_cache = cache::resolve_cache_store();
    // The credential stays in the loader. No response or log receives it.
    const auto token = lapilli::text::js_trim(setting("ANATOMIA_DISCORD_BOT_TOKEN"));
    if (!token.empty()) result->discord.emplace(token);
    return result;
}

const FlowServices& services(App& app) {
    auto& state = app.state<FlowState>();
    if (!state.services) state.services = resolve_services();
    return *state.services;
}

Unexpected<domains::WorkflowFailure> workflow_error(std::string message) {
    return Unexpected(domains::WorkflowFailure{domains::WorkflowCause{
        domains::WorkflowDiagnostic{domains::WorkflowError::InvalidInput, std::move(message)}}});
}

// The message Node's Error would carry, and whether a gate rather than the input refused.
struct Refusal {
    std::string message;
    bool gate = false;
};

Refusal describe(const domains::WorkflowFailure& failure) {
    if (const auto* rollback = std::get_if<domains::FileRollbackError>(&failure)) {
        return {"workflow write failed and " + std::to_string(rollback->restore_errors.size()) +
                    " before image(s) could not be restored",
                false};
    }
    return std::visit(
        [](const auto& cause) {
            using Cause = std::remove_cvref_t<decltype(cause)>;
            return Refusal{cause.message,
                           std::is_base_of_v<domains::DomainDiscoveryGateError, Cause>};
        },
        std::get<domains::WorkflowCause>(failure));
}

template <class T>
const T* cause_as(const domains::WorkflowFailure& failure) {
    const auto* cause = std::get_if<domains::WorkflowCause>(&failure);
    return cause ? std::get_if<T>(cause) : nullptr;
}

Response refused(const domains::WorkflowFailure& failure) {
    const auto refusal = describe(failure);
    return error_response(refusal.message, refusal.gate ? 409 : 400);
}

// One registered project and the directory of its editable domains.
struct Scope {
    ProjectManager& manager;
    Project project;
    std::string dir;

    [[nodiscard]] project::ProjectResult<ProjectManager::Context> context() const {
        return manager.get_context(project.id);
    }
    // Ignore the analysis in memory, because the files may have changed since.
    [[nodiscard]] project::ProjectResult<ProjectManager::Context> fresh_context() const {
        manager.cache().invalidate(project.id);
        return context();
    }
    // Register the directory which now holds the approved domains.
    [[nodiscard]] std::optional<std::string> save_registry() {
        project.ontology_dir = dir;
        static_cast<void>(manager.registry().update(project));
        const auto saved = manager.save();
        return saved ? std::nullopt : std::optional(saved.error().message);
    }
};

using ScopeHandler = Response (*)(const RouteRequest&, App&, Scope&);

template <ScopeHandler Run>
Response with_project(const RouteRequest& request, App& app) {
    auto* manager = app.manager();
    if (!manager) return error_response("flow requires manager mode", 501);
    const auto& id = request.param("id");
    auto project = manager->get(id);
    if (!project) return error_response("no such project \"" + id + "\"", 404);
    auto dir = project::effective_ontology_dir(*project).value_or(
        domains::domains_dir(project->root_path));
    Scope scope{*manager, std::move(*project), std::move(dir)};
    return Run(request, app, scope);
}

// JSON null has no members to read. Node throws there, outside the handler's own try block.
std::optional<Json> read_body(const RouteRequest& request) {
    auto body = request.json();
    if (body && body->is_null()) throw std::runtime_error("cannot read properties of null");
    return body;
}

bool confirmed(const Json& body) {
    const auto* confirm = body_member(body, "confirmApply");
    return confirm && confirm->is_boolean() && confirm->get<bool>();
}

Response detailed(std::string_view error, std::string_view detail, int status) {
    return json_response({{"error", error}, {"detail", detail}}, status);
}

Json definition_rows(std::string_view dir) {
    const auto definitions = domains::load_editable_domains(dir);
    if (!definitions) throw std::runtime_error(definitions.error().message);
    auto rows = Json::array();
    for (const auto& definition : *definitions) rows.push_back(domains::encode(definition));
    return rows;
}

// Count only the project's approved domains as owners, not the broad built-in ones.
Workflow<OrphanInvestigation> investigate(const core::AnalysisContext& ctx, std::string_view dir,
                                          double minimum) {
    const auto approved = domains::load_editable_domains(dir);
    if (!approved) return workflow_error(approved.error().message);
    core::AnalysisContext scoped;
    scoped.repo_path = ctx.repo_path;
    scoped.graph = ctx.graph;
    scoped.functions = ctx.functions;
    auto& owners = scoped.domains.emplace();
    if (ctx.domains) {
        std::ranges::copy_if(*ctx.domains, std::back_inserter(owners), [&](const auto& domain) {
            return std::ranges::any_of(*approved, [&](const auto& definition) {
                return definition.definition->name == domain.domain;
            });
        });
    }
    domains::discovery::OrphanInvestigationOptions options;
    options.min_group_functions = minimum;
    auto result = domains::discovery::investigate_orphan_functions(scoped, options);
    if (!result) return workflow_error(result.error().message);
    return std::move(*result);
}

Workflow<OrphanInvestigation> investigate_fresh(const Scope& scope, double minimum) {
    const auto ctx = scope.fresh_context();
    if (!ctx) return workflow_error(ctx.error().message);
    return investigate(**ctx, scope.dir, minimum);
}

Response project_drafts(const RouteRequest&, App&, Scope& scope) {
    return json_response({{"dir", scope.dir}, {"domains", definition_rows(scope.dir)}});
}

Response answer_draft(const DraftResult<Json>& proposal) {
    if (proposal) return json_response(*proposal);
    return error_response(proposal.error().message, proposal.error().status);
}

Response project_draft(const RouteRequest& request, App& app, Scope& scope) {
    const auto body = read_body(request).value_or(Json::object());
    const auto options = parse_draft_options(body);
    const auto& deps = services(app);
    std::optional<DraftSource> attachment;
    if (body_member(body, "discordMessageUrl")) {
        auto source = draft_source_from_discord(body, deps);
        if (!source) return error_response(source.error().message, source.error().status);
        attachment = std::move(*source);
    }
    const auto ctx = scope.context();
    if (!ctx) return error_response(ctx.error().message, 500);
    const DraftSource own{draft_evidence(**ctx), std::nullopt};
    return answer_draft(propose_drafts({{"project", scope.project.id}, {"dir", scope.dir}},
                                       attachment ? *attachment : own, own.evidence, scope.dir,
                                       options, deps));
}

// Answer 202 when the approval is on disk but a later step needs to be repeated.
Response unfinished(Json base, std::string_view recovery, const std::string& warning) {
    base["next"] = std::string(recovery) + "-required";
    base["recovery"] = recovery;
    base["warning"] = warning;
    return json_response(base, 202);
}

Response gate_a_refused(const domains::WorkflowFailure& failure) {
    if (const auto* stale = cause_as<domains::GateAApprovalConflictError>(failure)) {
        return json_response(
            {{"error", stale->kCode},
             {"expectedSnapshot", stale->expected_snapshot_id},
             {"actualSnapshot", stale->actual_snapshot_id},
             {"detail", "The spec, code, or domains changed; create a fresh proposal."}},
            409);
    }
    if (const auto* locked = cause_as<domains::GateAOverrideRequiredError>(failure)) {
        return json_response(
            {{"error", locked->kCode},
             {"domains", locked->domains},
             {"detail",
              "Select each edited locked domain in overrideNames before applying Gate A."}},
            409);
    }
    return refused(failure);
}

Response apply_gate_a(const RouteRequest& request, App&, Scope& scope) {
    const auto parsed = read_body(request);
    if (!parsed) return error_response("body must be JSON", 400);
    const auto& body = *parsed;
    if (!confirmed(body))
        return detailed("human_confirmation_required",
                        "Review/edit the proposals, then set confirmApply:true.", 409);
    if (body_member(body, "manualNames"))
        return detailed("manualNames_is_not_supported",
                        "manualNames cannot change Gate A locks. Send overrideNames as an "
                        "explicit array instead.",
                        400);
    if (body_member(body, "force"))
        return detailed("global_force_is_not_supported",
                        "Gate A does not allow a global force flag. Select each locked domain in "
                        "overrideNames.",
                        400);
    BodyReader reader;
    domains::ApplyGateAApprovalInput input;
    input.repo_root = scope.project.root_path;
    input.ontology_dir = scope.dir;
    input.drafts = reader.drafts(body_member(body, "drafts"));
    input.override_names = reader.override_names(body_member(body, "overrideNames"));
    input.expected_snapshot_id = reader.required(body_member(body, "snapshotId"), "snapshotId");
    const auto minimum = reader.group_size(body_member(body, "minGroupFunctions"));
    if (reader.failed()) return error_response(reader.error(), 400);
    input.compute_snapshot = [&](auto definitions) -> Workflow<std::string> {
        const auto ctx = scope.fresh_context();
        if (!ctx) return workflow_error(ctx.error().message);
        return draft_snapshot_id(draft_evidence(**ctx), definitions);
    };
    const auto result = domains::apply_gate_a_approval(input);
    if (!result) return gate_a_refused(result.error());

    Json base{{"project", scope.project.id},
              {"dir", scope.dir},
              {"applied", domains::to_json(result->applied)},
              {"gate", domains::to_json(result->gate)},
              {"writtenDomains", result->written_domain_paths}};
    if (const auto error = scope.save_registry()) {
        return unfinished(std::move(base), "registry-sync",
                          "Domains and the Gate A marker were applied, but project registry sync "
                          "failed. Persist project metadata before restart: " +
                              *error);
    }
    const auto orphans = investigate_fresh(scope, minimum);
    if (!orphans) {
        return unfinished(std::move(base), "orphan-reinspection",
                          "Domains and Gate A were applied, but orphan analysis failed. Re-run "
                          "orphan inspection: " +
                              describe(orphans.error()).message);
    }
    base["next"] = "orphan-review";
    base["orphans"] = domains::discovery::to_json(*orphans);
    return json_response(base);
}

Response explicit_drafts(const RouteRequest& request, App&) {
    const auto dir = request.query("dir").value_or("");
    if (dir.empty()) return error_response("dir query param is required", 400);
    return json_response({{"dir", dir}, {"domains", definition_rows(dir)}});
}

// The gate comes first, then the analysis, then the caller's threshold.
template <class ReadMinimum>
Workflow<OrphanInvestigation> investigate_approved(const Scope& scope,
                                                   const ReadMinimum& read_minimum,
                                                   ProjectManager::Context& ctx) {
    const auto gate = domains::require_gate_a_approval(scope.project.root_path, scope.dir);
    if (!gate) return Unexpected(gate.error());
    auto analyzed = scope.context();
    if (!analyzed) return workflow_error(analyzed.error().message);
    ctx = std::move(*analyzed);
    BodyReader reader;
    const double minimum = read_minimum(reader);
    if (reader.failed()) return workflow_error(reader.error());
    return investigate(*ctx, scope.dir, minimum);
}

Response orphans(const RouteRequest& request, App&, Scope& scope) {
    const Json minimum = request.query("minGroupFunctions").value_or("");
    ProjectManager::Context ctx;
    const auto investigation = investigate_approved(
        scope, [&](BodyReader& reader) { return reader.group_size(&minimum); }, ctx);
    if (!investigation) return refused(investigation.error());
    return json_response({{"project", scope.project.id},
                          {"investigation", domains::discovery::to_json(*investigation)}});
}

Response orphan_proposals(const RouteRequest& request, App& app, Scope& scope) {
    const auto body = request.json();
    if (!body) return error_response("body must be JSON", 400);
    ProjectManager::Context ctx;
    const auto minimum = [&](BodyReader& reader) {
        // Node reads this member inside its try block, so its TypeError becomes the answer.
        if (body->is_null())
            reader.fail("Cannot read properties of null (reading 'minGroupFunctions')");
        return reader.group_size(body_member(*body, "minGroupFunctions"));
    };
    const auto investigation = investigate_approved(scope, minimum, ctx);
    if (!investigation) return refused(investigation.error());
    BodyReader reader;
    const auto requested = reader.required(body_member(*body, "snapshotId"), "snapshotId");
    if (reader.failed()) return error_response(reader.error(), 400);
    if (requested != investigation->snapshot_id) {
        return json_response({{"error", "stale_orphan_investigation"},
                              {"requestedSnapshot", requested},
                              {"actualSnapshot", investigation->snapshot_id}},
                             409);
    }
    Json answer{{"project", scope.project.id},
                {"snapshotId", investigation->snapshot_id},
                {"proposals", Json::array()}};
    if (investigation->candidate_groups.empty()) return json_response(answer);
    const auto& deps = services(app);
    const auto llm = real_llm(deps);
    if (!llm) return error_response(llm.error().message, 501);
    domains::OrphanProposalOptions options;
    options.group_ids = reader.optional_strings(body_member(*body, "groupIds"), "groupIds");
    if (reader.failed()) return error_response(reader.error(), 400);
    options.model_id = deps.draft_model_id;
    options.cache = deps.orphan_proposal_cache.get();
    const auto clauses = ctx->spec_clauses.value_or(std::vector<SpecClause>{});
    const auto proposals =
        domains::synthesize_orphan_domain_proposals(*investigation, clauses, *llm, options);
    if (!proposals) return refused(proposals.error());
    for (const auto& proposal : *proposals)
        answer["proposals"].push_back(domains::to_json(proposal));
    return json_response(answer);
}

Response gate_b_refused(const domains::WorkflowFailure& failure) {
    const auto* stale = cause_as<domains::OrphanApprovalConflictError>(failure);
    if (!stale) return refused(failure);
    const bool spec = stale->dimension == domains::OrphanApprovalConflictError::Dimension::Spec;
    return json_response({{"error", stale->kCode},
                          {"dimension", spec ? "spec" : "analysis"},
                          {"expectedSnapshot", stale->expected_snapshot_id},
                          {"actualSnapshot", stale->actual_snapshot_id}},
                         409);
}

Workflow<domains::CurrentOrphanApprovalEvidence> current_evidence(const Scope& scope,
                                                                  double minimum) {
    const auto ctx = scope.fresh_context();
    if (!ctx) return workflow_error(ctx.error().message);
    auto current = investigate(**ctx, scope.dir, minimum);
    if (!current) return Unexpected(current.error());
    auto spec =
        domains::orphan_spec_snapshot_id((*ctx)->spec_clauses.value_or(std::vector<SpecClause>{}));
    if (!spec) return Unexpected(spec.error());
    return domains::CurrentOrphanApprovalEvidence{current->snapshot_id, std::move(*spec),
                                                  std::move(current->candidate_groups)};
}

Response apply_orphans(const RouteRequest& request, App&, Scope& scope) {
    const auto body = read_body(request);
    if (!body) return error_response("body must be JSON", 400);
    if (!confirmed(*body))
        return detailed("human_confirmation_required",
                        "Review each generated spec, add humanSupplement, then set "
                        "confirmApply:true.",
                        409);
    BodyReader reader;
    domains::ApproveOrphanDomainInput input;
    input.repo_root = scope.project.root_path;
    input.ontology_dir = scope.dir;
    input.proposals = reader.proposals(body_member(*body, "proposals"));
    input.analysis_snapshot_id = reader.required(body_member(*body, "snapshotId"), "snapshotId");
    const auto minimum = reader.group_size(body_member(*body, "minGroupFunctions"));
    if (reader.failed()) return error_response(reader.error(), 400);
    input.load_current_evidence = [&] { return current_evidence(scope, minimum); };
    const auto applied = domains::approve_and_apply_orphan_domains(input);
    if (!applied) return gate_b_refused(applied.error());

    domains::GateAReconcileSummary summary;
    for (const auto& definition : applied->definitions)
        summary.added.push_back(definition.definition->name);
    summary.accepted = summary.added;
    summary.total = summary.added.size();
    Json base{{"project", scope.project.id},
              {"dir", scope.dir},
              {"applied", domains::to_json(summary)},
              {"writtenSpecs", applied->written_specs},
              {"writtenDomains", applied->written_domains}};
    if (const auto error = scope.save_registry()) {
        return unfinished(
            std::move(base), "registry-sync",
            "Domain/spec files and the refreshed Gate A marker were applied, but "
            "project registry sync failed. Persist project metadata before restart: " +
                *error);
    }
    const auto residual = investigate_fresh(scope, minimum);
    if (!residual) {
        return unfinished(std::move(base), "orphan-reinspection",
                          "Domain/spec files were applied and Gate A was refreshed, but residual "
                          "analysis failed. Re-run orphan inspection: " +
                              describe(residual.error()).message);
    }
    base["next"] = "complete";
    base["residual"] = domains::discovery::to_json(*residual);
    return json_response(base);
}

std::string string_member(const Json& body, std::string_view name) {
    const auto* value = body_member(body, name);
    return value && value->is_string() ? value->get<std::string>() : std::string{};
}

DraftResult<DraftSource> unregistered_source(const Json& body, const FlowServices& deps) {
    if (body_member(body, "discordMessageUrl")) return draft_source_from_discord(body, deps);
    const auto repo = string_member(body, "repoPath");
    if (!repo.empty()) {
        core::AnalyzeOptions options;
        options.quiet = true;
        const auto ctx = core::analyze(repo, options);
        if (!ctx) return Unexpected(DraftFailure{500, ctx.error().message});
        return DraftSource{draft_evidence(*ctx), std::nullopt};
    }
    // One spec file has no module map.
    const auto file = string_member(body, "specPath");
    auto clauses = spec::parse_md_file(file);
    if (!clauses) {
        auto message = std::move(clauses.error().message);
#ifdef _WIN32
        // Node's Windows readFile reports the absolute open path on a missing file.
        constexpr std::string_view kMissing = "ENOENT: no such file or directory, open '";
        if (message == std::string(kMissing) + file + "'") {
            if (auto path = project::path::resolve(file))
                message = std::string(kMissing) + *path + "'";
        }
#endif
        return Unexpected(DraftFailure{500, std::move(message)});
    }
    DraftSource source;
    source.evidence.inputs.spec_clauses = std::move(*clauses);
    return source;
}

Response draft(const RouteRequest& request, App& app) {
    const auto parsed = read_body(request);
    if (!parsed) return error_response("body must be JSON", 400);
    const auto& body = *parsed;
    const auto repo = string_member(body, "repoPath");
    const bool discord = body_member(body, "discordMessageUrl") != nullptr;
    if (!discord && repo.empty() && string_member(body, "specPath").empty()) {
        return error_response(
            "discordMessageUrl, repoPath, or specPath is required. "
            "For a registered project use POST /api/projects/:id/flow/draft instead.",
            400);
    }
    const auto* explicit_dir = body_member(body, "dir");
    std::string dir;
    if (explicit_dir && explicit_dir->is_string())
        dir = explicit_dir->get<std::string>();
    else if (!discord && !repo.empty())
        dir = domains::domains_dir(repo);
    if (dir.empty()) {
        return error_response(
            "dir is required when discordMessageUrl or specPath is used without repoPath", 400);
    }
    const auto options = parse_draft_options(body);
    const auto& deps = services(app);
    const auto source = unregistered_source(body, deps);
    if (!source) return error_response(source.error().message, source.error().status);
    return answer_draft(
        propose_drafts({{"dir", dir}}, *source, source->evidence, dir, options, deps));
}

constexpr std::array kRoutes{
    RouteHandler{"GET", "/api/projects/:id/flow/drafts", with_project<project_drafts>},
    RouteHandler{"POST", "/api/projects/:id/flow/draft", with_project<project_draft>},
    RouteHandler{"POST", "/api/projects/:id/flow/apply", with_project<apply_gate_a>},
    RouteHandler{"GET", "/api/flow/drafts", explicit_drafts},
    RouteHandler{"GET", "/api/projects/:id/flow/orphans", with_project<orphans>},
    RouteHandler{"POST", "/api/projects/:id/flow/orphan-proposals", with_project<orphan_proposals>},
    RouteHandler{"POST", "/api/projects/:id/flow/orphan-apply", with_project<apply_orphans>},
    RouteHandler{"POST", "/api/flow/draft", draft}};
} // namespace

std::span<const RouteHandler> flow_routes() { return kRoutes; }
} // namespace anatomia::web
