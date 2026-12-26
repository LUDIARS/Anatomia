#include "knowledge/domain/spec_proposals.hpp"

#include "common/js/regex.hpp"
#include "knowledge/base/identity.hpp"
#include "knowledge/derived.hpp"
#include "knowledge/persistence.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>
#include <lapilli/url.hpp>

#include <algorithm>
#include <stdexcept>

namespace anatomia::knowledge {
namespace {
using Group = std::vector<const SpecClause*>;
std::string replace_all(std::string_view input, std::string_view pattern,
                        std::string_view replacement) {
    auto regex = js::Regex::compile(pattern, "g");
    if (!regex) throw std::invalid_argument(regex.error().message);
    auto replaced = regex->replace(input, replacement);
    if (!replaced) throw std::runtime_error(replaced.error().message);
    return lapilli::text::to_utf8(*replaced);
}
std::string readable(const std::string& key) {
    const auto plain = lapilli::url::decode_uri_component(key).value_or(key);
    return lapilli::text::js_trim(replace_all(replace_all(plain, "[-_]+", " "), R"(\s+)", " "));
}
std::string group_key(const SpecClause& clause) {
    if (clause.domain_refs && !clause.domain_refs->empty() &&
        !clause.domain_refs->front().empty()) {
        const auto& ref = clause.domain_refs->front();
        const auto split = ref.rfind('/');
        return split == std::string::npos ? ref : ref.substr(split + 1);
    }
    const auto key = lapilli::text::js_trim(clause.heading.substr(0, clause.heading.find(" / ")));
    return key.empty() ? "unresolved-domain" : key;
}
std::string first_sentence(std::string_view text) {
    auto result = replace_all(text, "\x60[^\x60]+\x60", "");
    result = replace_all(result, R"(\b(?:[A-Za-z0-9._-]+[/\\])+[A-Za-z0-9._-]+\b)", "");
    result = replace_all(result, R"(\s+)", " ");
    auto separator = js::Regex::compile(R"((?<=[。.!?])\s+)");
    if (!separator) throw std::invalid_argument(separator.error().message);
    auto sentences = separator->split(result, 1);
    if (!sentences) throw std::runtime_error(sentences.error().message);
    return sentences->empty()
               ? ""
               : lapilli::text::js_trim(lapilli::text::to_utf8(sentences->front().value()));
}
DomainProposal proposal_for(const SpecProposalInput& input, const std::string& key, Group group) {
    std::ranges::stable_sort(group, detail::precedes_id, &SpecClause::id);
    DomainProposal proposal;
    auto candidate = domain_entity_id(input.project_id, key);
    if (!candidate) throw std::invalid_argument(std::string{to_string(candidate.error())});
    proposal.candidate_id = std::move(*candidate);
    proposal.name = readable(key);
    const auto first = std::ranges::find_if(
        group, [](const auto* item) { return !lapilli::text::js_trim(item->text).empty(); });
    proposal.purpose = first_sentence(first == group.end() ? proposal.name : (*first)->text);
    for (const auto* clause : group) {
        const auto sentence = first_sentence(clause->text);
        if (!sentence.empty()) proposal.responsibilities.push_back(sentence);
        proposal.source_clause_ids.push_back(clause->id);
        proposal.evidence.deterministic.push_back({clause->id, "authored specification group"});
    }
    proposal.boundary.in_scope = proposal.source_clause_ids;
    proposal.assignable = true;
    proposal.source_revision = input.source_revision;
    proposal.analysis_snapshot_id = input.analysis_snapshot_id;
    proposal.expected_head = input.expected_head;
    if (key == "unresolved-domain")
        proposal.assumptions.emplace_back("domain name requires human review");
    auto ids = proposal.source_clause_ids;
    std::ranges::sort(ids, lapilli::text::JsLess{});
    auto bytes = input.project_id + "\n" + key;
    for (const auto& id : ids) bytes += "\n" + id;
    proposal.proposal_id = "proposal:domain:" + input.project_id + "/" +
                           lapilli::crypto::sha256_hex(bytes).substr(0, 20);
    return proposal;
}
} // namespace

KnowledgeResult<std::vector<DomainProposal>> propose_domains_from_spec(
    const SpecProposalInput& input) {
    try {
        lapilli::OrderedMap<std::string, Group> groups;
        std::vector<std::string> keys;
        for (const auto& clause : input.clauses) {
            const auto key = group_key(clause);
            if (!groups.has(key)) {
                groups.set(key, {});
                keys.push_back(key);
            }
            groups.get(key)->push_back(&clause);
        }
        std::ranges::stable_sort(keys, detail::precedes_id);
        std::vector<DomainProposal> result;
        for (const auto& key : keys) result.push_back(proposal_for(input, key, *groups.get(key)));
        return result;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, ex.what());
    }
}

DomainProposal apply_proposal_enrichment(const DomainProposal& proposal,
                                         const ProposalEnrichment& enrichment,
                                         const DomainProposal::ModelEvidence& evidence) {
    auto result = proposal;
    if (enrichment.purpose) result.purpose = *enrichment.purpose;
    if (enrichment.responsibilities) result.responsibilities = *enrichment.responsibilities;
    if (enrichment.boundary) result.boundary = *enrichment.boundary;
    if (const auto* parent = std::get_if<std::string>(&enrichment.parent_candidate_id))
        result.parent_candidate_id = *parent;
    else if (std::holds_alternative<std::nullptr_t>(enrichment.parent_candidate_id))
        result.parent_candidate_id.reset();
    result.evidence.llm.push_back(evidence);
    return result;
}
} // namespace anatomia::knowledge
