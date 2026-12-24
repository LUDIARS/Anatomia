// Domain: static-anatomy
#include "decode.hpp"
#include "fields.hpp"

namespace anatomia::tests::context::detail {
namespace {

SpecClause::UnitKind unit_kind(const Json& value) {
    using enum SpecClause::UnitKind;
    return choice<SpecClause::UnitKind>(value, {{"heading", Heading},
                                                {"paragraph", Paragraph},
                                                {"list-item", ListItem},
                                                {"table-row", TableRow},
                                                {"definition", Definition},
                                                {"code-reference", CodeReference}});
}

SpecClause::Modality modality(const Json& value) {
    using enum SpecClause::Modality;
    return choice<SpecClause::Modality>(value, {{"must", Must},
                                                {"must-not", MustNot},
                                                {"should", Should},
                                                {"may", May},
                                                {"descriptive", Descriptive}});
}

SpecClause::SourceLines source_lines(const Json& value) {
    return {.start = index(value.at("start")), .end = index(value.at("end"))};
}

SpecClause::Provenance provenance(const Json& value) {
    require(text(value.at("method")) == SpecClause::Provenance::kMethod);
    return {.source_revision = text(value.at("sourceRevision"))};
}

} // namespace

SpecClause clause(const Json& value) {
    return {.id = text(value.at("id")),
            .document_id = optional(value, "documentId", text),
            .explicit_id = optional(value, "explicitId", boolean),
            .source_file = text(value.at("sourceFile")),
            .heading = text(value.at("heading")),
            .text = text(value.at("text")),
            .unit_kind = optional(value, "unitKind", unit_kind),
            .structural_address = optional(value, "structuralAddress", text),
            .source_lines = optional(value, "sourceLines", source_lines),
            .revision_hash = optional(value, "revisionHash", text),
            .modality = optional(value, "modality", modality),
            .domain_refs = optional(value, "domainRefs", array_of(text)),
            .symbol_refs = optional(value, "symbolRefs", array_of(text)),
            .code_references = optional(value, "codeReferences", array_of(text)),
            .provenance = optional(value, "provenance", provenance),
            .embedding = nullable(array_of(number))(value.at("embedding"))};
}

Link link(const Json& value) {
    using enum LinkEvidence;
    return {.from = anchor(value.at("from")),
            .to = text(value.at("to")),
            .confidence = number(value.at("confidence")),
            .evidence = choice<LinkEvidence>(
                value.at("evidence"),
                {{"explicit", Explicit}, {"structural", Structural}, {"semantic", Semantic}}),
            .ratified = optional(value, "ratified", boolean)};
}

} // namespace anatomia::tests::context::detail
