#include "domains/workflow/orphan_proposals.hpp"

#include "cache/store.hpp"
#include "common/js/node_path.hpp"
#include "domains/discovery/investigate_orphans.hpp"
#include "domains/workflow/support.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/js_math.hpp>

#include <map>
#include <set>

namespace anatomia::domains {
namespace {
using workflow::Names;
using Group = discovery::OrphanFeatureGroup;
using Proposal = OrphanDomainProposal;
using Spec = GeneratedDomainSpecDraft;
using Clauses = std::span<const SpecClause>;
using lapilli::text::js_trim;
using lapilli::text::JsLess;
using Unique = std::set<std::string, JsLess>;
std::string digest(const Json& row) {
    return lapilli::crypto::sha256_hex(lapilli::json::stringify(row));
}
Names strings(const Json& row, std::string_view key) {
    Names result;
    if (!row.contains(key) || !row.at(key).is_array()) return result;
    for (const auto& value : row.at(key)) {
        auto text = js_trim(authoring::text_value(value));
        if (!text.empty()) result.push_back(std::move(text));
    }
    return result;
}
std::string string_at(const Json& row, std::string_view key) {
    return row.contains(key) && row.at(key).is_string() ? js_trim(row.at(key).get<std::string>())
                                                        : "";
}
Names references(const Names& requested, Clauses clauses) {
    Unique known, used;
    for (const auto& clause : clauses) {
        known.insert(clause.id);
        known.insert(clause.heading);
    }
    for (const auto& name : requested)
        if (known.contains(name)) used.insert(name);
    return {used.begin(), used.end()};
}
Json domain_record(const DomainDraft& domain) {
    return {{"name", domain.name},
            {"description", domain.description},
            {"pathPatterns", domain.path_patterns},
            {"namePatterns", domain.name_patterns},
            {"specRefs", domain.spec_refs},
            {"mechanics", domain.mechanics},
            {"rationale", domain.rationale}};
}
Json spec_record(const Spec& spec) {
    return {{"title", spec.title},
            {"purpose", spec.purpose},
            {"responsibilities", spec.responsibilities},
            {"inScope", spec.in_scope},
            {"outOfScope", spec.out_of_scope},
            {"dependencies", spec.dependencies},
            {"acceptanceCriteria", spec.acceptance_criteria},
            {"assumptions", spec.assumptions},
            {"openQuestions", spec.open_questions}};
}
Json cache_record(const Proposal& proposal) {
    auto evidence = Json::array();
    for (const auto& fn : proposal.evidence) {
        Json row = {{"anchor", fn.anchor.value}, {"name", fn.name},
                    {"signature", fn.signature}, {"signatureShape", fn.signature_shape},
                    {"file", fn.file},           {"line", fn.line},
                    {"endLine", fn.end_line},    {"reason", fn.kReason}};
        if (fn.enclosing_type) row["enclosingType"] = *fn.enclosing_type;
        evidence.push_back(std::move(row));
    }
    return {{"proposalId", proposal.proposal_id},
            {"snapshotId", proposal.snapshot_id},
            {"specSnapshotId", proposal.spec_snapshot_id},
            {"groupId", proposal.group_id},
            {"origin", proposal.kOrigin},
            {"domain", domain_record(proposal.domain)},
            {"spec", spec_record(proposal.spec)},
            {"evidence", evidence}};
}
Spec spec_from(const Json& row, std::string name, std::string description) {
    return {std::move(name),
            std::move(description),
            strings(row, "responsibilities"),
            strings(row, "inScope"),
            strings(row, "outOfScope"),
            strings(row, "dependencies"),
            strings(row, "acceptanceCriteria"),
            strings(row, "assumptions"),
            strings(row, "openQuestions")};
}
Proposal cached_proposal(const Json& row) {
    const auto& d = row.at("domain");
    const auto& s = row.at("spec");
    DomainDraft draft{d.at("name").get<std::string>(),
                      d.at("description").get<std::string>(),
                      strings(d, "pathPatterns"),
                      strings(d, "namePatterns"),
                      strings(d, "specRefs"),
                      strings(d, "mechanics"),
                      d.at("rationale").get<std::string>()};
    Proposal result{
        row.at("proposalId").get<std::string>(),
        row.at("snapshotId").get<std::string>(),
        row.at("specSnapshotId").get<std::string>(),
        row.at("groupId").get<std::string>(),
        std::move(draft),
        spec_from(s, s.at("title").get<std::string>(), s.at("purpose").get<std::string>()),
        {}};
    for (const auto& fn : row.at("evidence")) {
        discovery::OrphanFunctionLocation location{AnchorId{fn.at("anchor").get<std::string>()},
                                                   fn.at("name").get<std::string>(),
                                                   fn.at("signature").get<std::string>(),
                                                   fn.at("signatureShape").get<std::string>(),
                                                   {},
                                                   fn.at("file").get<std::string>(),
                                                   fn.at("line").get<std::size_t>(),
                                                   fn.at("endLine").get<std::size_t>()};
        if (fn.contains("enclosingType") && fn.at("enclosingType").is_string())
            location.enclosing_type = fn.at("enclosingType").get<std::string>();
        result.evidence.push_back(std::move(location));
    }
    return result;
}
WorkflowResult<Json> parse_response(const std::string& raw) {
    const auto start = raw.find('{');
    const auto end = raw.rfind('}');
    if (start == std::string::npos || end == std::string::npos || end <= start)
        return workflow::failure("orphan-domain LLM returned no JSON object", WorkflowError::Model);
    try {
        return lapilli::json::parse(raw.substr(start, end - start + 1));
    } catch (const std::exception& error) {
        return workflow::failure(
            "orphan-domain LLM returned malformed JSON: " + std::string{error.what()},
            WorkflowError::Model);
    }
}
WorkflowResult<Proposal> propose(const std::string& snapshot, const Group& group, Clauses clauses,
                                 const DraftCompletion& llm, const OrphanProposalOptions& options) {
    const auto spec_id = orphan_spec_snapshot_id(clauses);
    if (!spec_id) return Unexpected{spec_id.error()};
    const auto source = digest(
        {{"snapshotId", snapshot}, {"groupId", group.group_id}, {"specSnapshotId", *spec_id}});
    const auto key = cache::versioned_key(source, options.model_id.value_or("default"),
                                          kOrphanProposalPromptVersion);
    if (options.cache)
        if (const auto hit = options.cache->get(key); hit && hit->is_object())
            return cached_proposal(*hit);
    const auto reply = llm(assemble_orphan_proposal_prompt(group, clauses));
    if (!reply) return workflow::failure(reply.error().message, WorkflowError::Model);
    const auto row = parse_response(*reply);
    if (!row) return Unexpected{row.error()};
    const auto name = string_at(*row, "name");
    const auto description = string_at(*row, "description");
    if (name.empty() || description.empty())
        return workflow::failure(
            "orphan-domain LLM response requires non-empty name and description",
            WorkflowError::Model);
    DomainDraft domain{name,
                       description,
                       membership_patterns(group),
                       {},
                       references(strings(*row, "specRefs"), clauses),
                       strings(*row, "mechanics"),
                       string_at(*row, "rationale")};
    auto spec = spec_from(*row, name, description);
    const auto id = digest({{"snapshotId", snapshot},
                            {"specSnapshotId", *spec_id},
                            {"groupId", group.group_id},
                            {"domain", domain_record(domain)},
                            {"spec", spec_record(spec)}});
    Proposal proposal{id,
                      snapshot,
                      *spec_id,
                      group.group_id,
                      std::move(domain),
                      std::move(spec),
                      group.functions};
    if (options.cache) {
        const auto saved = options.cache->set(key, cache_record(proposal));
        if (!saved) return workflow::failure(saved.error(), WorkflowError::Cache);
    }
    return proposal;
}
} // namespace

std::string workflow::escaped(std::string_view input) {
    constexpr std::string_view kSpecial = R"(.*+?^${}()|[]\)";
    std::string result;
    for (const auto ch : input) {
        if (kSpecial.contains(ch)) result += '\\';
        result += ch;
    }
    return result;
}
WorkflowResult<std::string> orphan_spec_snapshot_id(std::span<const SpecClause> clauses) {
    try {
        std::vector<std::pair<std::string, Json>> ordered;
        for (const auto& c : clauses) {
            auto path = c.source_file;
            std::ranges::replace(path, '\\', '/');
            ordered.emplace_back(
                path + '\0' + c.id + '\0' + c.heading + '\0' + c.text,
                Json{{"id", c.id}, {"heading", c.heading}, {"sourceFile", path}, {"text", c.text}});
        }
        std::ranges::stable_sort(ordered, JsLess{}, [](const auto& item) { return item.first; });
        auto rows = Json::array();
        for (auto& [key, row] : ordered) rows.push_back(std::move(row));
        return digest(rows);
    } catch (const std::exception& error) {
        return workflow::failure(error.what(), WorkflowError::Digest);
    }
}
Names membership_patterns(const discovery::OrphanFeatureGroup& group) {
    Unique directories;
    for (const auto& fn : group.functions) {
        auto path = fn.file;
        std::ranges::replace(path, '\\', '/');
        directories.insert(node_path::posix::dirname(path));
    }
    Names patterns;
    for (const auto& dir : directories)
        patterns.push_back(
            dir == "."
                ? "^[^/]+$"
                : "(^|/)" + workflow::escaped(dir.starts_with("./") ? dir.substr(2) : dir) + "/");
    return patterns;
}
std::string assemble_orphan_proposal_prompt(const discovery::OrphanFeatureGroup& group,
                                            std::span<const SpecClause> clauses) {
    Names functions, specs;
    for (const auto& fn : group.functions)
        functions.push_back("- " + fn.name + " :: " + fn.signature + " (" + fn.file + ":" +
                            std::to_string(fn.line) + ")");
    std::vector<const SpecClause*> ordered;
    for (const auto& c : clauses) ordered.push_back(&c);
    std::ranges::stable_sort(ordered, JsLess{}, [](const auto* c) {
        return c->source_file + '\0' + c->heading + '\0' + c->id;
    });
    if (ordered.size() > 30) ordered.resize(30);
    for (const auto* c : ordered)
        specs.push_back("- " + c->heading + " [" + c->id +
                        "]: " + authoring::excerpt(c->text, 320));
    return workflow::joined(
        {"You are investigating a structurally grouped set of functions that belongs to no",
         "approved domain. Decide whether this LARGE group forms one coherent domain and",
         "draft its specification. Do not invent source symbols or locations; the evidence",
         "below is authoritative. Return concise JSON only (no Markdown/code fence).", "",
         "GROUP: " + group.label + " (" + std::to_string(group.function_count) +
             " functions, cohesion " + lapilli::js_math::js_to_fixed(group.cohesion, 3) + ")",
         workflow::joined(functions, "\n"), "",
         "EXISTING SPEC CONTEXT:", specs.empty() ? "(none)" : workflow::joined(specs, "\n"), "",
         "JSON shape:", R"({"name":"...","description":"...","rationale":"...",)",
         R"( "responsibilities":["..."],"inScope":["..."],"outOfScope":["..."],)",
         R"( "dependencies":["..."],"acceptanceCriteria":["..."],)",
         R"( "assumptions":["..."],"openQuestions":["..."],)",
         R"( "specRefs":["existing heading or id"],"mechanics":[]})"},
        "\n");
}
WorkflowResult<std::vector<OrphanDomainProposal>> synthesize_orphan_domain_proposals(
    const discovery::OrphanInvestigation& investigation, std::span<const SpecClause> clauses,
    const DraftCompletion& llm, const OrphanProposalOptions& options) {
    try {
        std::map<std::string, const Group*, JsLess> groups;
        for (const auto& group : investigation.candidate_groups) groups[group.group_id] = &group;
        Unique requested;
        if (options.group_ids && !options.group_ids->empty())
            requested.insert(options.group_ids->begin(), options.group_ids->end());
        else
            for (const auto& [id, group] : groups) requested.insert(id);
        for (const auto& id : requested)
            if (!groups.contains(id))
                return workflow::failure("unknown or non-candidate orphan group \"" + id + "\"");
        std::vector<Proposal> result;
        for (const auto& id : requested) {
            auto proposal =
                propose(investigation.snapshot_id, *groups.at(id), clauses, llm, options);
            if (!proposal) return Unexpected{proposal.error()};
            result.push_back(std::move(*proposal));
        }
        return result;
    } catch (const std::exception& error) {
        return workflow::failure(error.what(), WorkflowError::Model);
    }
}
} // namespace anatomia::domains
