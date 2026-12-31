#include "web/flow_draft.hpp"

#include "cache/store.hpp"
#include "core/analyze.hpp"
#include "domains/authoring/document.hpp"
#include "domains/authoring/json.hpp"
#include "domains/authoring/reconcile.hpp"
#include "domains/authoring/store.hpp"
#include "domains/core/ontology.hpp"
#include "spec/parse.hpp"
#include "web/flow_input.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::web {
namespace {
using lapilli::Json;
using Definitions = std::vector<domains::EditableDomainDef>;
using lapilli::text::JsLess;

Unexpected<DraftFailure> refuse(std::string message, int status = 500) {
    return Unexpected(DraftFailure{status, std::move(message)});
}

std::string stable_hash(const Json& value) {
    return lapilli::crypto::sha256_hex(lapilli::json::stringify(value));
}

std::string forward_slashes(std::string text) {
    std::ranges::replace(text, '\\', '/');
    return text;
}

// A string member that must not be blank when it is given.
DraftResult<std::optional<std::string>> optional_string(const Json& body, std::string_view name) {
    const auto* value = body_member(body, name);
    if (!value || value->is_null()) return std::optional<std::string>{};
    auto text =
        value->is_string() ? lapilli::text::js_trim(value->get<std::string>()) : std::string{};
    if (text.empty()) return refuse(std::string(name) + " must be a non-empty string", 400);
    return std::optional(std::move(text));
}

DraftResult<std::vector<domains::DomainDraft>> make_drafts(const domains::DraftInputs& inputs,
                                                           const DraftOptions& options,
                                                           const FlowServices& services) {
    if (options.no_llm) return domains::seed_drafts_from_structure(inputs);
    const auto llm = real_llm(services);
    if (!llm) return Unexpected(llm.error());
    auto drafts = domains::synthesize_domain_drafts(inputs, *llm, services.draft_cache.get(),
                                                    services.draft_model_id);
    if (!drafts) return refuse(drafts.error().message);
    return std::move(*drafts);
}

bool has_locks(const domains::EditableDomainDef& definition) {
    return definition.source == domains::DomainSource::Manual ||
           (definition.locked_fields && !definition.locked_fields->empty());
}
} // namespace

DraftOptions parse_draft_options(const Json& body) {
    DraftOptions options;
    const auto* no_llm = body_member(body, "noLlm");
    options.no_llm = no_llm && no_llm->is_boolean() && no_llm->get<bool>();
    const auto* only = body_member(body, "only");
    if (only && only->is_array()) {
        for (const auto& item : *only) {
            auto name = domains::authoring::text_value(item);
            if (!name.empty()) options.only.push_back(std::move(name));
        }
    }
    return options;
}

DraftEvidence draft_evidence(const core::AnalysisContext& ctx) {
    DraftEvidence evidence;
    if (ctx.spec_clauses) evidence.inputs.spec_clauses = *ctx.spec_clauses;
    for (const auto& file : ctx.files) evidence.inputs.file_paths.push_back(file.path);
    for (const auto& fn : ctx.functions)
        if (fn.id && !fn.id->value.empty()) evidence.source_anchors.push_back(fn.id->value);
    return evidence;
}

DraftResult<domains::DraftCompletion> real_llm(const FlowServices& services) {
    if (services.draft_llm) return *services.draft_llm;
    return refuse(
        "draft synthesis requires a real LLM. "
        "LUDIARS uses the claude CLI (claude -p, no API key) — "
        "ensure `claude` is on PATH or set ANATOMIA_LLM_BACKEND to a non-stub backend. "
        "Pass noLlm=true to use the deterministic skeleton seed instead.");
}

std::string draft_snapshot_id(const DraftEvidence& evidence,
                              std::span<const domains::EditableDomainDef> existing) {
    std::vector<std::pair<std::string, Json>> clauses;
    for (const auto& clause : evidence.inputs.spec_clauses) {
        const auto file = forward_slashes(clause.source_file);
        clauses.emplace_back(file + '\0' + clause.id, Json{{"id", clause.id},
                                                           {"sourceFile", file},
                                                           {"heading", clause.heading},
                                                           {"text", clause.text}});
    }
    std::ranges::stable_sort(clauses, JsLess{}, &std::pair<std::string, Json>::first);
    auto rows = Json::array();
    for (auto& entry : clauses) rows.push_back(std::move(entry.second));

    auto paths = evidence.inputs.file_paths;
    for (auto& path : paths) path = forward_slashes(std::move(path));
    std::ranges::sort(paths, JsLess{});
    auto anchors = evidence.source_anchors;
    std::ranges::sort(anchors, JsLess{});

    std::vector<std::pair<std::string, Json>> named;
    for (const auto& definition : existing) {
        auto row = domains::to_json(definition);
        row.erase("updatedAt");
        named.emplace_back(definition.definition->name, std::move(row));
    }
    std::ranges::stable_sort(named, JsLess{}, &std::pair<std::string, Json>::first);
    auto definitions = Json::array();
    for (auto& entry : named) definitions.push_back(std::move(entry.second));
    return stable_hash({{"clauses", std::move(rows)},
                        {"filePaths", paths},
                        {"sourceAnchors", anchors},
                        {"existingDomains", std::move(definitions)}});
}

DraftResult<DraftSource> draft_source_from_discord(const Json& body, const FlowServices& services) {
    const auto url = optional_string(body, "discordMessageUrl");
    if (!url) return Unexpected(url.error());
    if (!*url) return refuse("discordMessageUrl is required", 400);
    if (!services.discord)
        return refuse("Discord attachment download requires ANATOMIA_DISCORD_BOT_TOKEN", 501);
    const auto id = optional_string(body, "attachmentId");
    if (!id) return Unexpected(id.error());
    const auto name = optional_string(body, "attachmentName");
    if (!name) return Unexpected(name.error());
    auto file = services.discord->download({**url, *id, *name});
    if (!file) return refuse(file.error().message, file.error().status);
    auto clauses = spec::parse_md_text(file->text, file->source_label);
    if (!clauses) return refuse(clauses.error().message);
    DraftSource source;
    source.evidence.inputs.spec_clauses = std::move(*clauses);
    source.attachment = std::move(*file);
    return source;
}

DraftResult<Json> propose_drafts(Json response, const DraftSource& source,
                                 const DraftEvidence& snapshot, const std::string& dir,
                                 const DraftOptions& options, const FlowServices& services) {
    auto drafts = make_drafts(source.evidence.inputs, options, services);
    if (!drafts) return Unexpected(drafts.error());
    if (!options.only.empty()) {
        std::erase_if(*drafts, [&](const domains::DomainDraft& draft) {
            return std::ranges::find(options.only, draft.name) == options.only.end();
        });
    }
    const auto existing = domains::load_editable_domains(dir);
    if (!existing) return refuse(existing.error().message);
    const auto reconciled = domains::reconcile_drafts(*existing, *drafts);
    if (!reconciled) return refuse(reconciled.error().message);

    if (source.attachment) {
        const auto& file = *source.attachment;
        response["attachment"] = {{"id", file.id},
                                  {"name", file.name},
                                  {"size", file.size},
                                  {"contentType", file.content_type},
                                  {"sourceLabel", file.source_label}};
    }
    const auto snapshot_id = draft_snapshot_id(snapshot, *existing);
    auto rows = Json::array();
    for (const auto& draft : *drafts) rows.push_back(domains::to_json(draft));
    auto locked = Json::array();
    for (const auto& definition : *existing)
        if (has_locks(definition)) locked.push_back(definition.definition->name);
    response["snapshotId"] = snapshot_id;
    response["proposalId"] = stable_hash({{"snapshotId", snapshot_id}, {"drafts", rows}});
    response["drafts"] = std::move(rows);
    response["overrideCandidates"] = std::move(locked);
    response["preview"] = {{"added", reconciled->added},
                           {"updated", reconciled->updated},
                           {"preserved", reconciled->preserved},
                           {"total", reconciled->merged.size()}};
    return response;
}

} // namespace anatomia::web
