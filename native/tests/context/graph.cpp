// Domain: static-anatomy
#include "decode.hpp"
#include "fields.hpp"

namespace anatomia::tests::context::detail {
namespace {

CodeNode node(const Json& value) {
    return {.id = anchor(value.at("id")),
            .name = text(value.at("name")),
            .signature_shape = optional(value, "signatureShape", text),
            .kind = node_kind(value.at("kind")),
            .source_range = range(value.at("sourceRange")),
            .tags = optional(value, "tags", array_of(text))};
}

Edge edge(const Json& value) {
    return {.from = anchor(value.at("from")),
            .to = anchor(value.at("to")),
            .kind = edge_kind(value.at("kind"))};
}

UnresolvedCall unresolved(const Json& value) {
    using enum UnresolvedReason;
    return {.from = anchor(value.at("from")),
            .callee_name = text(value.at("calleeName")),
            .receiver_type = optional(value, "receiverType", text),
            .reason = choice<UnresolvedReason>(value.at("reason"),
                                               {{"abstract-no-impl", AbstractNoImpl},
                                                {"external-type", ExternalType},
                                                {"unresolved-receiver", UnresolvedReceiver},
                                                {"no-local-candidate", NoLocalCandidate}})};
}

SourceReferenceEvidence evidence(const Json& value) {
    return {.target = anchor(value.at("target")),
            .kind = reference_kind(value.at("kind")),
            .file = text(value.at("file")),
            .line = index(value.at("line")),
            .column = index(value.at("column")),
            .owner = nullable(anchor)(value.at("owner"))};
}

graph::FieldType field_type(const Json& value) {
    return {.type = nullable(text)(value.at("type")),
            .element_type = optional_nullable(value, "elementType", text),
            .init_call = optional(value, "initCall", text)};
}

graph::MethodInfo method(const Json& value) {
    return {.id = anchor(value.at("id")),
            .return_type = optional_nullable(value, "returnType", text),
            .return_element_type = optional_nullable(value, "returnElementType", text)};
}

lapilli::OrderedSet<std::string> string_set(const Json& value) {
    require(value.is_array());
    lapilli::OrderedSet<std::string> result;
    for (const auto& entry : value) result.add(text(entry));
    require(result.size() == value.size());
    return result;
}

graph::TypeRegistry registry(const Json& value) {
    return {.methods = map_of(text, map_of(text, array_of(method)))(value.at("methods")),
            .bases = map_of(text, array_of(text))(value.at("bases")),
            .fields = map_of(text, map_of(text, field_type))(value.at("fields")),
            .known = string_set(value.at("known")),
            .getters = map_of(text, map_of(text, array_of(anchor)))(value.at("getters")),
            .free_returns = map_of(text, string_set)(value.at("freeReturns"))};
}

} // namespace

graph::CodeGraph code_graph(const Json& value) {
    // Do not derive either index from edges. Their order and empty buckets are observable.
    const auto adjacency = map_of(anchor, array_of(edge));
    graph::CodeGraph result{
        .nodes = map_of(anchor, node)(value.at("nodes")),
        .adjacency = adjacency(value.at("adjacency")),
        .reverse_adjacency = adjacency(value.at("reverseAdjacency")),
        .edges = array_of(edge)(value.at("edges")),
        .type_registry = optional(value, "typeRegistry", registry),
        .reference_evidence = optional(value, "referenceEvidence", array_of(evidence)),
        .unresolved = optional(value, "unresolved", array_of(unresolved))};
    for (const auto& [key, entry] : result.nodes) require(key == entry.id);
    return result;
}

} // namespace anatomia::tests::context::detail
