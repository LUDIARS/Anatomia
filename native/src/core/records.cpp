// @spec 増分の仕組み（2 段）
#include "core/records.hpp"

#include "common/js/object.hpp"

#include <algorithm>
#include <array>
#include <concepts>
#include <stdexcept>
#include <type_traits>

namespace anatomia::core::records {
namespace {
using Syntax = SourceReferenceSyntax;
using Detections = std::vector<domains::DetectionResult>;

// Only the JSON boundary below catches a malformed field. A bad field invalidates the whole hit.
void require(bool valid) {
    if (!valid) throw std::invalid_argument{"invalid analysis record"};
}

template <class E>
    requires std::is_enum_v<E>
constexpr auto labels() {
    if constexpr (std::same_as<E, ReferenceKind>)
        return std::array{"call", "constructor", "callback-reference"};
    if constexpr (std::same_as<E, FunctionNode::Accessor>) return std::array{"get", "set"};
    if constexpr (std::same_as<E, domains::DomainRole>) return std::array{"semantic", "policy"};
    if constexpr (std::same_as<E, ViolationSeverity>) return std::array{"error", "warning", "info"};
    if constexpr (std::same_as<E, LinkEvidence>)
        return std::array{"explicit", "structural", "semantic"};
    if constexpr (std::same_as<E, SpecClause::UnitKind>)
        return std::array{"heading",   "paragraph",  "list-item",
                          "table-row", "definition", "code-reference"};
    if constexpr (std::same_as<E, SpecClause::Modality>)
        return std::array{"must", "must-not", "should", "may", "descriptive"};
}

template <class IO, class T>
void fields(IO& io, T& value);

// Required fields can hold explicit null. Optional fields use opt(), which also preserves
// the third, absent state of OptionalNullable.
struct Writer {
    Json object = Json::object();
    template <class T>
    static Json convert(const T& value) {
        if constexpr (std::same_as<T, AnchorId>)
            return value.value;
        else if constexpr (std::is_enum_v<T>)
            return labels<T>().at(static_cast<std::size_t>(value));
        else if constexpr (std::is_arithmetic_v<T> || std::same_as<T, std::string>)
            return value;
        else {
            Writer writer;
            fields(writer, value);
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
            const auto values = labels<T>();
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
        else {
            require(value.is_object());
            Reader reader{value};
            fields(reader, out);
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

// Source order here is the insertion order of Node's objects before JSON.stringify.
template <class IO, class T>
void fields(IO& io, T& v) {
    using Type = std::remove_const_t<T>;
    if constexpr (std::same_as<Type, FileNode>) {
        io("path", v.path);
        io("hash", v.hash);
        io("functions", v.functions);
        io.opt("types", v.types);
        io.opt("referenceSyntax", v.reference_syntax);
        io.opt("contentHash", v.content_hash);
        io.opt("templateKeys", v.template_keys);
    } else if constexpr (std::same_as<Type, FunctionNode>) {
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
    } else if constexpr (std::same_as<Type, SourceRange>) {
        io("start", v.start);
        io("end", v.end);
        io("filePath", v.file_path);
    } else if constexpr (std::same_as<Type, SourcePosition>) {
        io("line", v.line);
        io("column", v.column);
    } else if constexpr (std::same_as<Type, TypeDecl>) {
        io("name", v.name);
        io("bases", v.bases);
        io("filePath", v.file_path);
        io.opt("sourceRange", v.source_range);
        io.opt("fields", v.fields);
    } else if constexpr (std::same_as<Type, ParamInfo> || std::same_as<Type, FieldInfo>) {
        io("name", v.name);
        io("type", v.type);
        io.opt("elementType", v.element_type);
        if constexpr (std::same_as<Type, FieldInfo>) io.opt("initCall", v.init_call);
    } else if constexpr (std::same_as<Type, FunctionEdgeInfo>) {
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
    } else if constexpr (std::same_as<Type, CallSite> || std::same_as<Type, CallLocal>) {
        io("name", v.name);
        io("receiver", v.receiver);
        if constexpr (std::same_as<Type, CallLocal>) io("method", v.method);
    } else if constexpr (std::same_as<Type, RangeFor>) {
        io("loopVar", v.loop_var);
        io("explicitType", v.explicit_type);
        io("container", v.container);
        io.opt("containerCall", v.container_call);
    } else if constexpr (std::same_as<Type, RangeFor::ContainerCall>) {
        io("receiver", v.receiver);
        io("method", v.method);
    } else if constexpr (std::same_as<Type, Syntax>) {
        io.literal("version", Syntax::kVersion);
        io("scopes", v.scopes);
        io("bindings", v.bindings);
        io("exports", v.exports);
        io("references", v.references);
    } else if constexpr (std::same_as<Type, Syntax::Scope>) {
        io("parent", v.parent);
        io.opt("uncertain", v.uncertain);
    } else if constexpr (std::same_as<Type, Syntax::Binding>) {
        io("scope", v.scope);
        io("name", v.name);
        io("targets", v.targets);
        io.opt("imported", v.imported);
    } else if constexpr (std::same_as<Type, Syntax::Import>) {
        io("source", v.source);
        io("name", v.name);
    } else if constexpr (std::same_as<Type, Syntax::Export>) {
        io("name", v.name);
        io("binding", v.binding);
    } else if constexpr (std::same_as<Type, Syntax::Reference>) {
        io("scope", v.scope);
        io("name", v.name);
        io("kind", v.kind);
        io("line", v.line);
        io("column", v.column);
        io("owner", v.owner);
    } else if constexpr (std::same_as<Type, domains::DetectionResult>) {
        io("domain", v.domain);
        io.opt("role", v.role);
        io.opt("description", v.description);
        io("implementors", v.implementors);
        io("violations", v.violations);
        io("conforms", v.conforms);
    } else if constexpr (std::same_as<Type, Violation>) {
        io("ruleId", v.rule_id);
        io("anchors", v.anchors);
        io("evidence", v.evidence);
        io("severity", v.severity);
    } else if constexpr (std::same_as<Type, spec::SpecLinkResult>) {
        io("specClauses", v.spec_clauses);
        io("links", v.links);
    } else if constexpr (std::same_as<Type, Link>) {
        io("from", v.from);
        io("to", v.to);
        io("confidence", v.confidence);
        io("evidence", v.evidence);
        io.opt("ratified", v.ratified);
    } else if constexpr (std::same_as<Type, SpecClause>) {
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
    } else if constexpr (std::same_as<Type, SpecClause::SourceLines>) {
        io("start", v.start);
        io("end", v.end);
    } else if constexpr (std::same_as<Type, SpecClause::Provenance>) {
        io.literal("method", Type::kMethod);
        io("sourceRevision", v.source_revision);
    } else
        static_assert(!std::same_as<Type, Type>, "unknown analysis record");
}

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
} // namespace

Json encode(const FileNode& value) { return Writer::convert(value); }
Json encode(const FunctionNode& value) { return Writer::convert(value); }
Json encode(const Detections& value) { return Writer::convert(value); }
Json encode(const spec::SpecLinkResult& value) { return Writer::convert(value); }
std::optional<FileNode> file(const Json& data) { return decode<FileNode>(data); }
std::optional<Detections> detections(const Json& data) { return decode<Detections>(data); }
std::optional<spec::SpecLinkResult> spec_links(const Json& data) {
    return decode<spec::SpecLinkResult>(data);
}
} // namespace anatomia::core::records
