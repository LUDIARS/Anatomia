#include "parse_tree.hpp"
#include <set>

extern "C" const TSLanguage* tree_sitter_cpp();

namespace anatomia::dag {
namespace {
std::string text(TSNode node, std::string_view source) {
    const auto start = ts_node_start_byte(node);
    return std::string{source.substr(start, ts_node_end_byte(node) - start)};
}

// Same preorder as extractFunctions. Only definitions with a body participate.
std::expected<void, SourceError> collect(TSNode node, unsigned depth, std::vector<TSNode>& found) {
    constexpr unsigned max_depth = 128;
    if (depth > max_depth) return std::unexpected(SourceError::depth);
    if (std::string_view{ts_node_type(node)} == "function_definition") {
        const auto body = ts_node_child_by_field_name(node, "body", 4);
        if (!ts_node_is_null(body)) found.push_back(node);
    }
    const auto count = ts_node_child_count(node);
    for (uint32_t i = 0; i < count; ++i) {
        auto ok = collect(ts_node_child(node, i), depth + 1, found);
        if (!ok) return ok;
    }
    return {};
}

AstNode project(TSNode node, std::string_view source) {
    AstNode result{ts_node_type(node), ts_node_is_named(node), ts_node_is_extra(node), {}, {}};
    const auto count = ts_node_child_count(node);
    if (count == 0 || result.type == "string_literal") {
        result.text = text(node, source);
    } else {
        if (result.type == "qualified_identifier") result.text = text(node, source);
        result.children.reserve(count);
        for (uint32_t i = 0; i < count; ++i) {
            result.children.push_back(project(ts_node_child(node, i), source));
        }
    }
    return result;
}

std::expected<NormalizedFunction, SourceError>
normalize_definition(TSNode definition, std::string_view source, std::vector<std::string>* calls) {
    const auto parent = ts_node_parent(definition);
    if (ts_node_is_null(parent)) return std::unexpected(SourceError::unsupported);
    std::vector<Ancestor> ancestors;
    for (auto n = ts_node_parent(parent); !ts_node_is_null(n); n = ts_node_parent(n)) {
        Ancestor item{ts_node_type(n), {}, {}};
        const auto name = ts_node_child_by_field_name(n, "name", 4);
        if (!ts_node_is_null(name)) {
            item.name_kind = ts_node_type(name);
            item.name = text(name, source);
        }
        ancestors.push_back(std::move(item));
    }
    const auto owner = project(definition, source);
    auto normalized = normalize_function({"cpp", cpp_native_sha256, false,
                                          ts_node_type(parent), &owner, ancestors}, calls);
    if (!normalized) {
        return std::unexpected(normalized.error() == NormalizeError::depth ?
                               SourceError::depth : SourceError::unsupported);
    }
    return std::move(*normalized);
}

std::expected<TranslationUnit, SourceError>
parse(std::string_view source, std::string_view location, bool single, bool verify=false,
      std::vector<std::uint32_t>* ends=nullptr, GraphUnit* graph=nullptr) {
    auto tree = detail::parse_tree(source, location, tree_sitter_cpp());
    if (!tree) return std::unexpected(tree.error());
    const auto root = ts_tree_root_node(tree->get());
    std::vector<TSNode> definitions;
    auto ok = collect(root, 1, definitions);
    if (!ok) return std::unexpected(ok.error());
    if (single && definitions.size() > 1) return std::unexpected(SourceError::multiple);
    if (verify && (definitions.empty() || definitions.size()>4 ||
        definitions.size()!=ts_node_child_count(root))) return std::unexpected(SourceError::unsupported);
    std::set<std::string> names;
    TranslationUnit functions;
    functions.reserve(definitions.size());
    for (const auto definition : definitions) {
        auto result = normalize_definition(definition, source, graph ? &graph->calls.emplace_back() : nullptr);
        if (!result) return std::unexpected(result.error());
        auto ids = make_anchors(result->body, result->signature, location);
        if (!ids) return std::unexpected(SourceError::digest);
        const auto body=ts_node_child_by_field_name(definition,"body",4);
        const auto start=ts_node_start_byte(definition);
        auto sig=source.substr(start,ts_node_start_byte(body)-start);
        while (!sig.empty() && std::string_view(" \r\n\t").contains(sig.back())) sig.remove_suffix(1);
        if (verify) {
            if (!ts_node_eq(ts_node_parent(definition),root) || result->name!=result->qualified_name ||
                result->name.contains("::") ||
                !names.insert(result->name).second) return std::unexpected(SourceError::unsupported);
            // The isolated gate has no resolution for external state. Known
            // local/parameter identifiers are emitted as $vN or $pN.
            std::string_view normalized=result->body;
            while (!graph && normalized.contains("(id ")) {
                normalized.remove_prefix(normalized.find("(id ")+4);
                if (!normalized.starts_with("$v") && !normalized.starts_with("$p"))
                    return std::unexpected(SourceError::unsupported);
            }
        }
        if (ends) ends->push_back(ts_node_end_point(definition).row);
        functions.push_back({std::move(*result),std::move(*ids),ts_node_start_point(definition).row,
                             std::string(sig)});
    }
    return functions;
}
}

std::expected<TranslationUnit, SourceError>
anchor_unit(std::string_view source, std::string_view location) {
    return parse(source, location, false);
}

static std::expected<TranslationUnit, SourceError>
verified(std::string_view source,std::string_view location,std::vector<std::uint32_t>* ends,GraphUnit* graph=nullptr) {
    // No annotations, macros, string contents or non-ASCII indexing here.
    for (unsigned char c:source)
        if ((c<32 && c!='\n' && c!='\t') || c>126 ||
            std::string_view("#/\\\"'$").contains(c))
            return std::unexpected(SourceError::unsupported);
    return parse(source,location,false,true,ends,graph);
}

std::expected<TranslationUnit, SourceError>
anchor_verify_unit(std::string_view source,std::string_view location) {
    return verified(source,location,nullptr);
}

std::expected<GraphUnit, SourceError>
graph_unit(std::string_view source,std::string_view location) {
    GraphUnit out;
    auto unit=verified(source,location,&out.located.ends,&out);
    if (!unit) return std::unexpected(unit.error());
    out.located.functions=std::move(*unit);
    return out;
}

std::expected<LocatedUnit, SourceError>
located_verify_unit(std::string_view source,std::string_view location) {
    LocatedUnit out;
    auto unit=verified(source,location,&out.ends);
    if (!unit) return std::unexpected(unit.error());
    out.functions=std::move(*unit);
    return out;
}

std::expected<SourceAnchor, SourceError>
anchor_source(std::string_view source, std::string_view location) {
    auto unit = parse(source, location, true);
    if (!unit) return std::unexpected(unit.error());
    if (unit->empty()) return std::unexpected(SourceError::no_body);
    return std::move(unit->front());
}
}
