// Domain: static-anatomy
#include "decode.hpp"
#include "fields.hpp"

namespace anatomia::tests::context::detail {
namespace {

using Syntax = SourceReferenceSyntax;

Syntax::Scope scope_record(const Json& value) {
    return {.parent = nullable(index)(value.at("parent")),
            .uncertain = optional(value, "uncertain", boolean)};
}

Syntax::Import imported(const Json& value) {
    return {.source = text(value.at("source")), .name = text(value.at("name"))};
}

Syntax::Binding binding(const Json& value) {
    return {.scope = index(value.at("scope")),
            .name = text(value.at("name")),
            .targets = array_of(anchor)(value.at("targets")),
            .imported = optional(value, "imported", imported)};
}

Syntax::Export exported(const Json& value) {
    return {.name = text(value.at("name")), .binding = text(value.at("binding"))};
}

Syntax::Reference reference(const Json& value) {
    return {.scope = index(value.at("scope")),
            .name = text(value.at("name")),
            .kind = reference_kind(value.at("kind")),
            .line = index(value.at("line")),
            .column = index(value.at("column")),
            .owner = nullable(anchor)(value.at("owner"))};
}

Syntax syntax(const Json& value) {
    require(index(value.at("version")) == Syntax::kVersion);
    return {.scopes = array_of(scope_record)(value.at("scopes")),
            .bindings = array_of(binding)(value.at("bindings")),
            .exports = array_of(exported)(value.at("exports")),
            .references = array_of(reference)(value.at("references"))};
}

ParamInfo param(const Json& value) {
    return {.name = text(value.at("name")),
            .type = nullable(text)(value.at("type")),
            .element_type = optional_nullable(value, "elementType", text)};
}

FieldInfo field(const Json& value) {
    return {.name = text(value.at("name")),
            .type = nullable(text)(value.at("type")),
            .element_type = optional_nullable(value, "elementType", text),
            .init_call = optional(value, "initCall", text)};
}

TypeDecl declaration(const Json& value) {
    return {.name = text(value.at("name")),
            .bases = array_of(text)(value.at("bases")),
            .fields = optional(value, "fields", array_of(field)),
            .file_path = text(value.at("filePath")),
            .source_range = optional(value, "sourceRange", range)};
}

auto receiver(const Json& value) { return nullable(array_of(text))(value.at("receiver")); }

CallSite call(const Json& value) {
    return {.name = text(value.at("name")), .receiver = receiver(value)};
}

CallLocal local(const Json& value) {
    return {.name = text(value.at("name")),
            .receiver = receiver(value),
            .method = text(value.at("method"))};
}

RangeFor::ContainerCall container_call(const Json& value) {
    return {.receiver = receiver(value), .method = text(value.at("method"))};
}

RangeFor range_for(const Json& value) {
    return {.loop_var = text(value.at("loopVar")),
            .explicit_type = nullable(text)(value.at("explicitType")),
            .container = nullable(text)(value.at("container")),
            .container_call = optional(value, "containerCall", container_call)};
}

FunctionEdgeInfo edge_info(const Json& value) {
    return {.anchor_id = anchor(value.at("anchorId")),
            .calls = array_of(call)(value.at("calls")),
            .read_field_names = array_of(text)(value.at("readFieldNames")),
            .write_field_names = array_of(text)(value.at("writeFieldNames")),
            .symbol_types = record_of(text)(value.at("symbolTypes")),
            .container_elem = record_of(text)(value.at("containerElem")),
            .call_locals = array_of(local)(value.at("callLocals")),
            .range_fors = array_of(range_for)(value.at("rangeFors")),
            .self_type = optional(value, "selfType", text),
            .property_reads = optional(value, "propertyReads", array_of(call))};
}

FunctionNode::Accessor accessor(const Json& value) {
    using enum FunctionNode::Accessor;
    return choice<FunctionNode::Accessor>(value, {{"get", Get}, {"set", Set}});
}

} // namespace

FunctionNode function_node(const Json& value) {
    return {.id = nullable(anchor)(value.at("id")),
            .structural_hash = optional(value, "structuralHash", text),
            .signature_shape = optional(value, "signatureShape", text),
            .lexical_context = optional(value, "lexicalContext", array_of(text)),
            .name = text(value.at("name")),
            .signature = text(value.at("signature")),
            .enclosing_type = optional(value, "enclosingType", text),
            .params = optional(value, "params", array_of(param)),
            .return_type = optional_nullable(value, "returnType", text),
            .return_element_type = optional_nullable(value, "returnElementType", text),
            .accessor = optional(value, "accessor", accessor),
            .source_range = range(value.at("sourceRange")),
            .body_ast = {},
            .edge_info = optional_nullable(value, "edgeInfo", edge_info),
            .template_matches = optional(value, "templateMatches", record_of(nullable(text)))};
}

FileNode file_node(const Json& value) {
    return {.reference_syntax = optional(value, "referenceSyntax", syntax),
            .path = text(value.at("path")),
            .hash = nullable(text)(value.at("hash")),
            .content_hash = optional(value, "contentHash", text),
            .functions = array_of(function_node)(value.at("functions")),
            .types = optional(value, "types", array_of(declaration)),
            .template_keys = optional(value, "templateKeys", array_of(text))};
}

} // namespace anatomia::tests::context::detail
