// @implements SPEC-knowledge-adapter-migration
#include "knowledge/requests.hpp"

#include "domains/authoring/document.hpp"
#include "knowledge/persistence.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace anatomia::knowledge {
namespace {
using Strings = std::vector<std::string>;
using Signals = std::vector<DomainAssignmentCandidate::Evidence>;

// The TypeError text of a JavaScript property access, or a diagnostic of the gate itself.
class RequestError : public std::invalid_argument {
    using std::invalid_argument::invalid_argument;
};

// value[key], where a null pointer stands for undefined.
const Json* property(const Json* value, std::string_view key) {
    if (!value || value->is_null())
        throw RequestError("Cannot read properties of " +
                           std::string{value ? "null" : "undefined"} + " (reading '" +
                           std::string{key} + "')");
    if (!value->is_object() || !value->contains(key)) return nullptr;
    return &value->at(key);
}

bool truthy(const Json* value) {
    if (!value || value->is_null()) return false;
    if (value->is_boolean()) return value->get<bool>();
    if (value->is_string()) return !value->get_ref<const std::string&>().empty();
    if (value->is_number()) {
        const auto number = lapilli::json::js_number_value(*value);
        return number < 0 || number > 0;
    }
    return true;
}

// String(value). No revision, head or id is ever the word "undefined".
std::string text(const Json* value) {
    return value ? domains::authoring::text_value(*value) : "undefined";
}

std::optional<std::string> nullable_text(const Json* value) {
    if (value && value->is_null()) return std::nullopt;
    return text(value);
}

OptionalNullable<std::string> review_ref(const Json* value) {
    if (!value) return std::monostate{};
    if (value->is_null()) return nullptr;
    return text(value);
}

double number(const Json* value) {
    return value && value->is_number() ? lapilli::json::js_number_value(*value) : 0;
}

std::size_t line_number(const Json* value) {
    const auto line = number(value);
    constexpr double kMax = 9007199254740991;
    return line >= 0 && line <= kMax ? static_cast<std::size_t>(line) : 0;
}

Strings strings(const Json* value) {
    Strings result;
    if (value && value->is_array())
        for (const auto& item : *value) result.push_back(text(&item));
    return result;
}

template <class T, std::size_t N>
T named(const Json* value, const std::array<std::string_view, N>& names, T fallback) {
    const auto found = std::ranges::find(names, text(value));
    return found == names.end() ? fallback : static_cast<T>(found - names.begin());
}

// `value.length`, which is undefined and therefore never 0 for an object, a number or a boolean.
const Json& list(const Json* value, std::string_view expression) {
    property(value, "length");
    if (!value->is_array()) throw RequestError(std::string{expression} + " is not iterable");
    return *value;
}

template <class T, class Decode>
KnowledgeResult<T> guarded(Decode decode) {
    try {
        return decode();
    } catch (const std::exception& error) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, error.what());
    }
}

// The first property that rendering the domain document would fail to read, in reading order.
std::optional<std::string> render_error(const Json& proposal, const Json* hierarchy) {
    try {
        property(hierarchy, "find");
        for (const auto* key : {"name", "candidateId"})
            property(property(&proposal, key), "normalize");
        property(property(&proposal, "responsibilities"), "length");
        const auto* boundary = property(&proposal, "boundary");
        for (const auto* key : {"inScope", "outOfScope"})
            property(property(boundary, key), "length");
        return std::nullopt;
    } catch (const RequestError& error) {
        return error.what();
    }
}

DomainProposal decode_proposal(const Json& row) {
    const auto at = [&row](std::string_view key) { return property(&row, key); };
    DomainProposal proposal;
    const auto* critical = at("uxCritical");
    if (critical && !critical->is_boolean())
        throw RequestError("proposal " + text(at("proposalId")) +
                           " uxCritical must be boolean when present");
    if (critical) proposal.ux_critical = critical->get<bool>();
    proposal.proposal_id = text(at("proposalId"));
    proposal.candidate_id = text(at("candidateId"));
    proposal.name = text(at("name"));
    proposal.purpose = text(at("purpose"));
    proposal.responsibilities = strings(at("responsibilities"));
    if (const auto* boundary = at("boundary"); boundary && boundary->is_object()) {
        proposal.boundary.in_scope = strings(property(boundary, "inScope"));
        proposal.boundary.out_of_scope = strings(property(boundary, "outOfScope"));
    }
    proposal.assignable = truthy(at("assignable"));
    proposal.source_clause_ids = strings(at("sourceClauseIds"));
    proposal.source_revision = text(at("sourceRevision"));
    proposal.analysis_snapshot_id = text(at("analysisSnapshotId"));
    proposal.expected_head = nullable_text(at("expectedHead"));
    proposal.expected_domain_content_hash = nullable_text(at("expectedDomainContentHash"));
    proposal.received = std::make_shared<const Json>(row);
    return proposal;
}

Signals decode_signals(const Json* value) {
    static constexpr auto kKinds = std::to_array<std::string_view>(
        {"explicit-annotation", "ratified-spec-link", "signature", "call-neighborhood",
         "path-pattern", "name-pattern", "negative-boundary"});
    Signals result;
    if (!value || !value->is_array()) return result;
    for (const auto& row : *value) {
        if (!row.is_object()) continue;
        DomainAssignmentCandidate::Evidence item;
        item.kind =
            named(property(&row, "kind"), kKinds, AssignmentEvidenceKind::ExplicitAnnotation);
        item.detail = text(property(&row, "detail"));
        item.confidence = number(property(&row, "confidence"));
        if (const auto* anchor = property(&row, "sourceAnchor")) item.source_anchor = text(anchor);
        result.push_back(std::move(item));
    }
    return result;
}

CodeSymbolEvidence decode_symbol(const Json* value) {
    const auto at = [value](std::string_view key) { return property(value, key); };
    CodeSymbolEvidence symbol;
    symbol.source_revision = text(at("sourceRevision"));
    symbol.symbol_id = text(at("symbolId"));
    symbol.language = text(at("language"));
    symbol.qualified_name = text(at("qualifiedName"));
    symbol.source_path = text(at("sourcePath"));
    symbol.start_line = line_number(at("startLine"));
    symbol.end_line = line_number(at("endLine"));
    symbol.signature = text(at("signature"));
    symbol.signature_shape = text(at("signatureShape"));
    symbol.content_fingerprint = text(at("contentFingerprint"));
    return symbol;
}

DomainAssignmentAction decode_action(const Json& row) {
    static constexpr auto kActions =
        std::to_array<std::string_view>({"assign-existing", "move", "unassign", "abstain"});
    const auto at = [&row](std::string_view key) { return property(&row, key); };
    DomainAssignmentAction action;
    if (row.is_null()) {
        action.malformed = "Cannot read properties of null (reading 'analysisSnapshotId')";
        return action;
    }
    action.received = std::make_shared<const Json>(row);
    action.analysis_snapshot_id = text(at("analysisSnapshotId"));
    action.expected_head = nullable_text(at("expectedHead"));
    action.proposal_id = text(at("proposalId"));
    // Any other word assigns, because the gate only compares with "abstain".
    action.action = named(at("action"), kActions, AssignmentActionKind::AssignExisting);
    if (const auto* symbol = at("symbol"); symbol && !symbol->is_null())
        action.symbol = decode_symbol(symbol);
    else
        action.malformed = "Cannot read properties of " +
                           std::string{symbol ? "null" : "undefined"} +
                           " (reading 'sourceRevision')";
    action.before_owner = nullable_text(at("beforeOwner"));
    if (const auto* owner = at("afterOwner"); truthy(owner)) action.after_owner = text(owner);
    action.related_domain_ids = strings(at("relatedDomainIds"));
    action.confidence = number(at("confidence"));
    action.positive_evidence = decode_signals(at("positiveEvidence"));
    action.negative_evidence = decode_signals(at("negativeEvidence"));
    action.rationale = text(at("rationale"));
    return action;
}

std::vector<SemanticOkfWrite> decode_writes(const Json* value) {
    if (!value || !value->is_array()) throw RequestError("okfWrites must be an array");
    std::vector<SemanticOkfWrite> writes;
    for (const auto& row : *value) {
        const auto* path = truthy(&row) ? property(&row, "path") : nullptr;
        if (!path || !path->is_string() || path->get_ref<const std::string&>().empty())
            throw RequestError("okfWrites entries require a path");
        writes.push_back({text(path), text(property(&row, "content")),
                          nullable_text(property(&row, "expectedContentHash"))});
    }
    return writes;
}

DomainDriftInput decode_drift(const Json& row) {
    const auto at = [&row](std::string_view key) { return property(&row, key); };
    DomainDriftInput input;
    const auto* valid = at("hierarchyValid");
    input.hierarchy_valid = !(valid && valid->is_boolean() && !valid->get<bool>());
    input.domain_id = text(at("domainId"));
    const auto optional = [&at](std::string_view key) -> std::optional<Strings> {
        const auto* value = at(key);
        return value && value->is_array() ? std::optional{strings(value)} : std::nullopt;
    };
    input.stale_clause_ids = optional("staleClauseIds");
    input.contradicts_boundary = truthy(at("contradictsBoundary"));
    input.overlap_domain_ids = optional("overlapDomainIds");
    input.boundary_drift_evidence = optional("boundaryDriftEvidence");
    for (const auto* key : {"clauseIds", "symbolIds"}) property(at(key), "length");
    input.clause_ids = strings(at("clauseIds"));
    input.symbol_ids = strings(at("symbolIds"));
    if (!input.symbol_ids.empty()) property(at("expectedSymbolIds"), "includes");
    input.expected_symbol_ids = strings(at("expectedSymbolIds"));
    return input;
}
} // namespace

KnowledgeResult<GateAApproval> decode_gate_a(const Json& body) {
    return guarded<GateAApproval>([&] {
        // `{ ...null }` is an empty object, so the gate reports the missing confirmation.
        const auto request = body.is_object() ? body : Json::object();
        const auto at = [&request](std::string_view key) { return property(&request, key); };
        GateAApproval approval;
        approval.confirm_apply = truthy(at("confirmApply"));
        if (!approval.confirm_apply) return approval;
        const auto* hierarchy = at("hierarchy");
        for (const auto& row : list(at("proposals"), "request.proposals")) {
            approval.proposals.push_back(decode_proposal(row));
            if (!approval.malformed) approval.malformed = render_error(row, hierarchy);
        }
        if (hierarchy && hierarchy->is_array())
            for (const auto& row : *hierarchy)
                approval.hierarchy.push_back(
                    {text(property(&row, "childId")), text(property(&row, "parentId"))});
        approval.expected_head = nullable_text(at("expectedHead"));
        approval.review_ref = review_ref(at("reviewRef"));
        return approval;
    });
}

KnowledgeResult<GateBApproval> decode_gate_b(const Json& body) {
    return guarded<GateBApproval>([&] {
        const auto request = body.is_object() ? body : Json::object();
        const auto at = [&request](std::string_view key) { return property(&request, key); };
        GateBApproval approval;
        approval.confirm_apply = truthy(at("confirmApply"));
        if (!approval.confirm_apply) return approval;
        for (const auto& row : list(at("actions"), "request.actions"))
            approval.actions.push_back(decode_action(row));
        approval.expected_head = nullable_text(at("expectedHead"));
        approval.code_revision = text(at("codeRevision"));
        approval.review_ref = review_ref(at("reviewRef"));
        return approval;
    });
}

KnowledgeResult<GateCApproval> decode_gate_c(const Json& body) {
    return guarded<GateCApproval>([&] {
        using Kind = SemanticDomainProposal::Kind;
        static constexpr auto kKinds =
            std::to_array<std::string_view>({"split", "merge", "boundary", "hierarchy"});
        const auto at = [&body](std::string_view key) { return property(&body, key); };
        GateCApproval approval;
        // The write root is applied before the gate, so malformed files are reported first.
        approval.okf_writes = decode_writes(at("okfWrites"));
        approval.confirm_apply = truthy(at("confirmApply"));
        if (!approval.confirm_apply) return approval;
        const auto& proposals = list(at("proposals"), "request.proposals");
        const auto kind = text(at("kind"));
        const bool same = std::ranges::all_of(
            proposals, [&kind](const Json& row) { return text(property(&row, "kind")) == kind; });
        if (!proposals.empty() && !same)
            throw RequestError("Gate C proposal kind does not match the requested operation");
        approval.kind = named(at("kind"), kKinds, Kind::Split);
        for (const auto& row : proposals) {
            SemanticDomainProposal proposal;
            proposal.proposal_id = text(property(&row, "proposalId"));
            proposal.kind = approval.kind;
            proposal.source_revision = text(property(&row, "sourceRevision"));
            proposal.analysis_snapshot_id = text(property(&row, "analysisSnapshotId"));
            proposal.expected_head = nullable_text(property(&row, "expectedHead"));
            approval.proposals.push_back(std::move(proposal));
        }
        if (const auto* operations = at("operations")) approval.received_operations = *operations;
        approval.expected_head = nullable_text(at("expectedHead"));
        approval.review_ref = review_ref(at("reviewRef"));
        return approval;
    });
}

KnowledgeResult<std::vector<DomainDriftInput>> decode_drift_inputs(const Json& inputs) {
    return guarded<std::vector<DomainDriftInput>>([&] {
        std::vector<DomainDriftInput> result;
        for (const auto& row : inputs) result.push_back(decode_drift(row));
        return result;
    });
}
} // namespace anatomia::knowledge
