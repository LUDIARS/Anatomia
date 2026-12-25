#include "serialize.hpp"

#include "core/records.hpp"

#include <array>
#include <concepts>
#include <type_traits>

namespace anatomia::tests::core {
namespace {
using anatomia::core::records::encode;
constexpr std::array kEdges{"calls",      "depends",   "reads",   "writes",
                            "implements", "overrides", "includes"};
constexpr std::array kNodes{"function", "method", "class", "module", "file"};

Json sequence(const auto& items, auto project) {
    auto output = Json::array();
    for (const auto& item : items) output.push_back(project(item));
    return output;
}

Json pairs(const auto& items, auto project) {
    return sequence(items, [&](const auto& item) {
        const auto& [key, value] = item;
        if constexpr (std::same_as<std::remove_cvref_t<decltype(key)>, AnchorId>)
            return Json::array({key.value, project(value)});
        else
            return Json::array({key, project(value)});
    });
}

void nullable(Json& result, const char* name, const OptionalNullable<std::string>& field) {
    if (const auto* text = std::get_if<std::string>(&field))
        result[name] = *text;
    else if (std::holds_alternative<std::nullptr_t>(field))
        result[name] = nullptr;
}

Json method(const graph::MethodInfo& item) {
    Json value = {{"id", item.id.value}};
    nullable(value, "returnType", item.return_type);
    nullable(value, "returnElementType", item.return_element_type);
    return value;
}

Json field(const graph::FieldType& item) {
    Json value = {{"type", item.type ? Json(*item.type) : Json(nullptr)}};
    nullable(value, "elementType", item.element_type);
    if (item.init_call) value["initCall"] = *item.init_call;
    return value;
}

Json registry(const graph::TypeRegistry& r) {
    const auto strings = [](const auto& names) { return Json(names.values()); };
    return {{"methods", pairs(r.methods,
                              [](const auto& methods) {
                                  return pairs(methods, [](const auto& group) {
                                      return sequence(group, method);
                                  });
                              })},
            {"bases", pairs(r.bases, [](const auto& names) { return Json(names); })},
            {"fields", pairs(r.fields, [](const auto& fields) { return pairs(fields, field); })},
            {"known", strings(r.known)},
            {"getters", pairs(r.getters,
                              [](const auto& getters) {
                                  return pairs(getters, [](const auto& ids) {
                                      return sequence(ids, [](const auto& id) { return id.value; });
                                  });
                              })},
            {"freeReturns", pairs(r.free_returns, strings)}};
}

Json node(const CodeNode& n) {
    const auto pos = [](const SourcePosition& p) {
        return Json{{"line", p.line}, {"column", p.column}};
    };
    const auto& range = n.source_range;
    Json value = {{"id", n.id.value}, {"name", n.name}};
    if (n.signature_shape) value["signatureShape"] = *n.signature_shape;
    value["kind"] = kNodes.at(static_cast<std::size_t>(n.kind));
    value["sourceRange"] = {
        {"start", pos(range.start)}, {"end", pos(range.end)}, {"filePath", range.file_path}};
    if (n.tags) value["tags"] = *n.tags;
    return value;
}

Json edges(const std::vector<Edge>& items) {
    return sequence(items, [](const Edge& e) {
        return Json{{"from", e.from.value},
                    {"to", e.to.value},
                    {"kind", kEdges.at(static_cast<std::size_t>(e.kind))}};
    });
}

Json reference(const SourceReferenceEvidence& e) {
    constexpr std::array kKinds{"call", "constructor", "callback-reference"};
    return {{"target", e.target.value}, {"kind", kKinds.at(static_cast<std::size_t>(e.kind))},
            {"file", e.file},           {"line", e.line},
            {"column", e.column},       {"owner", e.owner ? Json(e.owner->value) : Json(nullptr)}};
}

Json unresolved(const UnresolvedCall& c) {
    constexpr std::array kReasons{"abstract-no-impl", "external-type", "unresolved-receiver",
                                  "no-local-candidate"};
    Json value = {{"from", c.from.value}, {"calleeName", c.callee_name}};
    if (c.receiver_type) value["receiverType"] = *c.receiver_type;
    value["reason"] = kReasons.at(static_cast<std::size_t>(c.reason));
    return value;
}

Json raw(const graph::CodeGraph& g) {
    Json value = Json::object();
    value["nodes"] = pairs(g.nodes, node);
    value["adjacency"] = pairs(g.adjacency, edges);
    value["reverseAdjacency"] = pairs(g.reverse_adjacency, edges);
    value["edges"] = edges(g.edges);
    if (g.type_registry) value["typeRegistry"] = registry(*g.type_registry);
    if (g.reference_evidence)
        value["referenceEvidence"] = sequence(*g.reference_evidence, reference);
    if (g.unresolved) value["unresolved"] = sequence(*g.unresolved, unresolved);
    return value;
}

Json filter(const NodeFilter& f) {
    Json result = Json::object();
    if (f.kind) result["kind"] = kNodes.at(static_cast<std::size_t>(*f.kind));
    if (f.name_pattern) result["namePattern"] = *f.name_pattern;
    if (f.signature_shape_pattern) result["signatureShapePattern"] = *f.signature_shape_pattern;
    if (f.path_pattern) result["pathPattern"] = *f.path_pattern;
    if (f.tags) result["tags"] = *f.tags;
    return result;
}

Json predicate(const Predicate& p) {
    return std::visit(
        []<class T>(const T& v) -> Json {
            if constexpr (std::same_as<T, Predicate::EdgeForbidden>)
                return {{"type", "EdgeForbidden"},
                        {"from", filter(v.from)},
                        {"to", filter(v.to)},
                        {"kind", kEdges.at(static_cast<std::size_t>(v.kind))}};
            else if constexpr (std::same_as<T, Predicate::And> || std::same_as<T, Predicate::Or>)
                return {{"type", std::same_as<T, Predicate::And> ? "And" : "Or"},
                        {"children", sequence(v.children, predicate)}};
            else if constexpr (std::same_as<T, Predicate::Not>)
                return {{"type", "Not"}, {"child", predicate(*v.child)}};
            else if constexpr (std::same_as<T, Predicate::TemplatePredicate>)
                return {{"type", "TemplatePredicate"}, {"templateId", v.template_id}};
            else {
                Json value;
                if constexpr (std::same_as<T, Predicate::NoCycle>)
                    value = {{"type", "NoCycle"}, {"scope", filter(v.scope)}};
                else
                    value = {
                        {"type", std::same_as<T, Predicate::FanInCap> ? "FanInCap" : "FanOutCap"},
                        {"target", filter(v.target)},
                        {"max", v.max}};
                if (v.kind) value["kind"] = kEdges.at(static_cast<std::size_t>(*v.kind));
                return value;
            }
        },
        p.value);
}

Json rule(const Rule& r) {
    return {{"id", r.id},
            {"scope", r.scope == RuleScope::Domain ? "domain" : "global"},
            {"description", r.description},
            {"predicate", predicate(r.predicate)},
            {"severity", r.severity == RuleSeverity::Warn ? "warn" : "block"}};
}
} // namespace

Json serialize(const anatomia::core::AnalysisContext& context) {
    const auto& profile = context.project_profile.value();
    Json result = {
        {"repoPath", context.repo_path},
        {"projectProfile",
         {{"kind", profile.kind == project::ProjectKind::Generic ? "generic" : "unity"},
          {"defaultGraphView",
           profile.default_graph_view == project::GraphViewMode::Class ? "class" : "function"}}}};
    result["graph"] = raw(context.graph.raw());
    result["files"] = sequence(context.files, [](const auto& f) { return encode(f); });
    result["functions"] = sequence(context.functions, [](const auto& f) { return encode(f); });
    auto linked = encode(spec::SpecLinkResult{context.spec_clauses.value(), context.links.value()});
    result["specClauses"] = std::move(linked.at("specClauses"));
    result["links"] = std::move(linked.at("links"));
    result["domains"] = encode(context.domains.value());
    result["policyResults"] = encode(context.policy_results.value());
    result["rules"] = sequence(context.rules.value(), rule);
    result["skipped"] = sequence(context.skipped.value(), [](const auto& s) {
        return Json{{"filePath", s.file_path}, {"reason", s.reason}};
    });
    result["semanticLinked"] = context.semantic_linked.value();
    if (const auto& p = context.partial) {
        auto& partial = result["partial"];
        if (p->paths) partial["paths"] = *p->paths;
        if (p->domains) partial["domains"] = *p->domains;
        if (p->spec) partial["spec"] = *p->spec;
    }
    return result;
}
} // namespace anatomia::tests::core
