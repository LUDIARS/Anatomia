#pragma once

#include "common/js/object.hpp"
#include "common/types.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <utility>

// One field table per record, read by a writer and by a reader. Include common/json_records.hpp
// to encode the shared records. This header is for a layer that adds records of its own.
namespace anatomia::records::detail {

// Only the JSON boundary (decode) catches a malformed field. A bad field invalidates the record.
inline void require(bool valid) {
    if (!valid) throw std::invalid_argument{"invalid record"};
}

template <class E>
    requires std::is_enum_v<E>
struct Labels;

template <>
struct Labels<ReferenceKind> {
    static constexpr auto kNames =
        std::to_array<std::string_view>({"call", "constructor", "callback-reference"});
};
template <>
struct Labels<FunctionNode::Accessor> {
    static constexpr auto kNames = std::to_array<std::string_view>({"get", "set"});
};
template <>
struct Labels<NodeKind> {
    static constexpr auto kNames =
        std::to_array<std::string_view>({"function", "method", "class", "module", "file"});
};
template <>
struct Labels<EdgeKind> {
    static constexpr auto kNames = std::to_array<std::string_view>(
        {"calls", "depends", "reads", "writes", "implements", "overrides", "includes"});
};
template <>
struct Labels<RuleScope> {
    static constexpr auto kNames = std::to_array<std::string_view>({"global", "domain"});
};
template <>
struct Labels<RuleSeverity> {
    static constexpr auto kNames = std::to_array<std::string_view>({"block", "warn"});
};
template <>
struct Labels<ViolationSeverity> {
    static constexpr auto kNames = std::to_array<std::string_view>({"error", "warning", "info"});
};
template <>
struct Labels<LinkEvidence> {
    static constexpr auto kNames =
        std::to_array<std::string_view>({"explicit", "structural", "semantic"});
};
template <>
struct Labels<SpecClause::UnitKind> {
    static constexpr auto kNames = std::to_array<std::string_view>(
        {"heading", "paragraph", "list-item", "table-row", "definition", "code-reference"});
};
template <>
struct Labels<SpecClause::Modality> {
    static constexpr auto kNames =
        std::to_array<std::string_view>({"must", "must-not", "should", "may", "descriptive"});
};
template <>
struct Labels<GateResult::Gate> {
    static constexpr auto kNames =
        std::to_array<std::string_view>({"rule_conformance", "duplication", "spec_linkage",
                                         "coupling_delta", "convention_drift", "plan_conformance"});
};

template <class E>
[[nodiscard]] constexpr std::string_view label(E value) {
    return Labels<E>::kNames.at(static_cast<std::size_t>(value));
}

[[nodiscard]] Json predicate(const Predicate& value);
// Throws like the other readers. Use it through decode().
[[nodiscard]] Predicate read_predicate(const Json& data);

// The keys of one record, in the order in which Node's objects receive them. A layer adds its own
// record with a specialization of Fields, and its own enum with one of Labels.
template <class T>
struct Fields;

template <>
struct Fields<FileNode> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("path", v.path);
        io("hash", v.hash);
        io("functions", v.functions);
        io.opt("types", v.types);
        io.opt("referenceSyntax", v.reference_syntax);
        io.opt("contentHash", v.content_hash);
        io.opt("templateKeys", v.template_keys);
    }
};

template <>
struct Fields<FunctionNode> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io.no_ast();
        io("id", v.id);
        io("name", v.name);
        io("signature", v.signature);
        io.opt("lexicalContext", v.lexical_context);
        io.opt("enclosingType", v.enclosing_type);
        io.opt("params", v.params);
        io.opt("returnType", v.return_type);
        io.opt("returnElementType", v.return_element_type);
        io.opt("accessor", v.accessor);
        io("sourceRange", v.source_range);
        io.opt("signatureShape", v.signature_shape);
        io.opt("structuralHash", v.structural_hash);
        io.opt("edgeInfo", v.edge_info);
        io.opt("templateMatches", v.template_matches);
    }
};

template <>
struct Fields<SourceRange> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("start", v.start);
        io("end", v.end);
        io("filePath", v.file_path);
    }
};

template <>
struct Fields<SourcePosition> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("line", v.line);
        io("column", v.column);
    }
};

template <>
struct Fields<TypeDecl> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("name", v.name);
        io("bases", v.bases);
        io("filePath", v.file_path);
        io.opt("sourceRange", v.source_range);
        io.opt("fields", v.fields);
    }
};

template <>
struct Fields<ParamInfo> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("name", v.name);
        io("type", v.type);
        io.opt("elementType", v.element_type);
    }
};

template <>
struct Fields<FieldInfo> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("name", v.name);
        io("type", v.type);
        io.opt("elementType", v.element_type);
        io.opt("initCall", v.init_call);
    }
};

template <>
struct Fields<FunctionEdgeInfo> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("anchorId", v.anchor_id);
        io("calls", v.calls);
        io("readFieldNames", v.read_field_names);
        io("writeFieldNames", v.write_field_names);
        io("symbolTypes", v.symbol_types);
        io("containerElem", v.container_elem);
        io("callLocals", v.call_locals);
        io("rangeFors", v.range_fors);
        io.opt("selfType", v.self_type);
        io.opt("propertyReads", v.property_reads);
    }
};

template <>
struct Fields<CallSite> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("name", v.name);
        io("receiver", v.receiver);
    }
};

template <>
struct Fields<CallLocal> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("name", v.name);
        io("receiver", v.receiver);
        io("method", v.method);
    }
};

template <>
struct Fields<RangeFor> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("loopVar", v.loop_var);
        io("explicitType", v.explicit_type);
        io("container", v.container);
        io.opt("containerCall", v.container_call);
    }
};

template <>
struct Fields<RangeFor::ContainerCall> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("receiver", v.receiver);
        io("method", v.method);
    }
};

template <>
struct Fields<SourceReferenceSyntax> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io.literal("version", SourceReferenceSyntax::kVersion);
        io("scopes", v.scopes);
        io("bindings", v.bindings);
        io("exports", v.exports);
        io("references", v.references);
    }
};

template <>
struct Fields<SourceReferenceSyntax::Scope> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("parent", v.parent);
        io.opt("uncertain", v.uncertain);
    }
};

template <>
struct Fields<SourceReferenceSyntax::Binding> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("scope", v.scope);
        io("name", v.name);
        io("targets", v.targets);
        io.opt("imported", v.imported);
    }
};

template <>
struct Fields<SourceReferenceSyntax::Import> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("source", v.source);
        io("name", v.name);
    }
};

template <>
struct Fields<SourceReferenceSyntax::Export> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("name", v.name);
        io("binding", v.binding);
    }
};

template <>
struct Fields<SourceReferenceSyntax::Reference> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("scope", v.scope);
        io("name", v.name);
        io("kind", v.kind);
        io("line", v.line);
        io("column", v.column);
        io("owner", v.owner);
    }
};

template <>
struct Fields<Violation> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("ruleId", v.rule_id);
        io("anchors", v.anchors);
        io("evidence", v.evidence);
        io("severity", v.severity);
    }
};

template <>
struct Fields<Link> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("from", v.from);
        io("to", v.to);
        io("confidence", v.confidence);
        io("evidence", v.evidence);
        io.opt("ratified", v.ratified);
    }
};

template <>
struct Fields<SpecClause> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("id", v.id);
        io.opt("documentId", v.document_id);
        io.opt("explicitId", v.explicit_id);
        io("sourceFile", v.source_file);
        io("heading", v.heading);
        io("text", v.text);
        io.opt("unitKind", v.unit_kind);
        io.opt("structuralAddress", v.structural_address);
        io.opt("sourceLines", v.source_lines);
        io.opt("revisionHash", v.revision_hash);
        io.opt("modality", v.modality);
        io.opt("domainRefs", v.domain_refs);
        io.opt("symbolRefs", v.symbol_refs);
        io.opt("codeReferences", v.code_references);
        io.opt("provenance", v.provenance);
        io("embedding", v.embedding);
    }
};

template <>
struct Fields<SpecClause::SourceLines> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("start", v.start);
        io("end", v.end);
    }
};

template <>
struct Fields<SpecClause::Provenance> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io.literal("method", SpecClause::Provenance::kMethod);
        io("sourceRevision", v.source_revision);
    }
};

template <>
struct Fields<CodeNode> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("id", v.id);
        io("name", v.name);
        io("kind", v.kind);
        io("sourceRange", v.source_range);
        io.opt("signatureShape", v.signature_shape);
        io.opt("tags", v.tags);
    }
};

template <>
struct Fields<Edge> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("from", v.from);
        io("to", v.to);
        io("kind", v.kind);
    }
};

template <>
struct Fields<NodeFilter> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io.opt("kind", v.kind);
        io.opt("namePattern", v.name_pattern);
        io.opt("signatureShapePattern", v.signature_shape_pattern);
        io.opt("pathPattern", v.path_pattern);
        io.opt("tags", v.tags);
    }
};

template <>
struct Fields<Rule> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("id", v.id);
        io("scope", v.scope);
        io("description", v.description);
        io("predicate", v.predicate);
        io("severity", v.severity);
    }
};

template <>
struct Fields<NearestEntry> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("entryId", v.entry_id);
        io("classes", v.classes);
        io("name", v.name);
        io("path", v.path);
        io("distance", v.distance);
    }
};

template <>
struct Fields<ContextBundle> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("landingAnchor", v.landing_anchor);
        io("applicableRules", v.applicable_rules);
        io("specClauses", v.spec_clauses);
        io("exemplars", v.exemplars);
        io("impactRadius", v.impact_radius);
        io("existingDomains", v.existing_domains);
        io("nearestEntries", v.nearest_entries);
    }
};

template <>
struct Fields<GateResult> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("gate", v.gate);
        io("pass", v.pass);
        io("anchors", v.anchors);
        io("suggestion", v.suggestion);
    }
};

template <>
struct Fields<Verdict> {
    template <class IO, class V>
    static void visit(IO& io, V& v) {
        io("pass", v.pass);
        io("gates", v.gates);
        io("anchors", v.anchors);
        io("suggestion", v.suggestion);
    }
};

// Required fields can hold explicit null. Optional fields use opt(), which also preserves
// the third, absent state of OptionalNullable.
struct Writer {
    Json object = Json::object();
    template <class T>
    static Json convert(const T& value) {
        if constexpr (std::same_as<T, AnchorId>)
            return value.value;
        else if constexpr (std::is_enum_v<T>)
            return label(value);
        else if constexpr (std::same_as<T, Predicate>)
            return predicate(value);
        else if constexpr (std::is_arithmetic_v<T> || std::same_as<T, std::string>)
            return value;
        else {
            Writer writer;
            Fields<T>::visit(writer, value);
            return std::move(writer.object);
        }
    }
    template <class T>
    static Json convert(const std::optional<T>& value) {
        return value ? convert(*value) : Json(nullptr);
    }
    template <class T>
    static Json convert(const std::vector<T>& values) {
        Json array = Json::array();
        for (const auto& value : values) array.push_back(convert(value));
        return array;
    }
    template <class T>
    static Json convert(const lapilli::OrderedMap<std::string, T>& values) {
        Json record = Json::object();
        for (const auto& [name, value] : values) record[name] = convert(value);
        js::order_keys(record);
        return record;
    }
    template <class T>
    void operator()(const char* key, const T& value) {
        object[key] = convert(value);
    }
    template <class T>
    void opt(const char* key, const std::optional<T>& value) {
        if (value) (*this)(key, *value);
    }
    template <class T>
    void opt(const char* key, const OptionalNullable<T>& value) {
        if (const auto* item = std::get_if<T>(&value))
            (*this)(key, *item);
        else if (std::holds_alternative<std::nullptr_t>(value))
            object[key] = nullptr;
    }
    void literal(const char* key, const Json& value) { object[key] = value; }
    void no_ast() const {}
};

struct Reader {
    const Json& object;
    template <class T>
    static void convert(const Json& value, T& out) {
        if constexpr (std::same_as<T, AnchorId>)
            value.get_to(out.value);
        else if constexpr (std::is_enum_v<T>) {
            const auto& values = Labels<T>::kNames;
            const auto& name = value.get_ref<const std::string&>();
            const auto it = std::ranges::find(values, name);
            require(it != values.end());
            out = static_cast<T>(it - values.begin());
        } else if constexpr (std::same_as<T, std::size_t>) {
            require(value.is_number_unsigned());
            const auto index = value.get<Json::number_unsigned_t>();
            require(std::in_range<std::size_t>(index));
            out = static_cast<std::size_t>(index);
        } else if constexpr (std::same_as<T, double>) {
            require(value.is_number());
            value.get_to(out);
        } else if constexpr (std::same_as<T, bool> || std::same_as<T, std::string>)
            value.get_to(out);
        else if constexpr (std::same_as<T, Predicate>)
            out = read_predicate(value);
        else {
            require(value.is_object());
            Reader reader{value};
            Fields<T>::visit(reader, out);
        }
    }
    template <class T>
    static void convert(const Json& value, std::optional<T>& out) {
        if (!value.is_null()) convert(value, out.emplace(T{}));
    }
    template <class T>
    static void convert(const Json& value, std::vector<T>& out) {
        require(value.is_array());
        for (const auto& element : value) convert(element, out.emplace_back());
    }
    template <class T>
    static void convert(const Json& value, lapilli::OrderedMap<std::string, T>& out) {
        require(value.is_object());
        for (const auto& [name, entry] : value.items()) {
            T item{};
            convert(entry, item);
            out.set(name, std::move(item));
        }
    }
    template <class T>
    void operator()(const char* key, T& out) const {
        convert(object.at(key), out);
    }
    template <class T>
    void opt(const char* key, std::optional<T>& out) const {
        if (auto it = object.find(key); it != object.end()) convert(*it, out.emplace(T{}));
    }
    template <class T>
    void opt(const char* key, OptionalNullable<T>& out) const {
        if (auto it = object.find(key); it != object.end()) {
            if (it->is_null())
                out = nullptr;
            else
                convert(*it, out.template emplace<T>());
        }
    }
    void literal(const char* key, const Json& value) const { require(object.at(key) == value); }
    void no_ast() const { require(!object.contains("bodyAst")); }
};

template <class T>
std::optional<T> decode(const Json& data) {
    try {
        T result{};
        Reader::convert(data, result);
        return result;
    } catch (const Json::exception&) {
        return std::nullopt;
    } catch (const std::invalid_argument&) {
        return std::nullopt;
    }
}
} // namespace anatomia::records::detail
