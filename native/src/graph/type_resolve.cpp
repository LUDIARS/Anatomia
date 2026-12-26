#include "graph/type_resolve.hpp"

#include "graph/detail.hpp"

#include <algorithm>
#include <utility>

namespace anatomia::graph {
namespace {
using detail::ensure;
using detail::nonempty;
using detail::present;

template <class T>
const T* member(const TypeRegistry::Members<T>& members, const std::string& type,
                const std::string& name) {
    const auto* own = members.get(type);
    return own ? own->get(name) : nullptr;
}

// Free returns are useful only when unique. A method may have several overloads.
void add_function(TypeRegistry& reg, const FunctionNode& fn) {
    if (!fn.id || fn.id->value.empty()) return;
    if (!present(fn.enclosing_type)) {
        if (auto result = nonempty(fn.return_type)) {
            ensure(reg.free_returns, fn.name).add(*result);
        }
        return;
    }
    const auto& type = *fn.enclosing_type;
    reg.known.add(type);
    const auto pos = fn.name.rfind("::");
    const auto name = pos == std::string::npos ? fn.name : fn.name.substr(pos + 2);
    auto& methods = ensure(ensure(reg.methods, type), name);
    if (std::ranges::find(methods, *fn.id, &MethodInfo::id) == methods.end()) {
        const auto nullable =
            [](const OptionalNullable<std::string>& value) -> OptionalNullable<std::string> {
            if (const auto* text = std::get_if<std::string>(&value)) {
                return *text;
            }
            return nullptr;
        };
        methods.push_back({*fn.id, nullable(fn.return_type), nullable(fn.return_element_type)});
    }
    if (fn.accessor == FunctionNode::Accessor::Get) {
        auto& ids = ensure(ensure(reg.getters, type), name);
        if (!std::ranges::contains(ids, *fn.id)) ids.push_back(*fn.id);
    }
}

// Merge bases from partial declarations and keep the first field of each name.
void add_type(TypeRegistry& reg, const TypeDecl& decl) {
    reg.known.add(decl.name);
    if (auto* existing = reg.bases.get(decl.name)) {
        for (const auto& base : decl.bases)
            if (!std::ranges::contains(*existing, base)) existing->push_back(base);
    } else
        reg.bases.set(decl.name, decl.bases);
    if (!decl.fields || decl.fields->empty()) return;
    auto& fields = ensure(reg.fields, decl.name);
    for (const auto& field : *decl.fields) {
        if (!fields.has(field.name))
            fields.set(field.name, {field.type, field.element_type,
                                    present(field.init_call) ? field.init_call : std::nullopt});
    }
}

// Repeated bases and overload records contribute an anchor only once.
std::vector<AnchorId> method_ids(const TypeRegistry& reg, const std::string& type,
                                 const std::string& method, bool inherited_only) {
    lapilli::OrderedSet<AnchorId> ids;
    for (const auto& current : reg.hierarchy(type)) {
        if (inherited_only && current == type) continue;
        if (const auto* methods = member(reg.methods, current, method)) {
            for (const auto& info : *methods) ids.add(info.id);
        }
    }
    return ids.values();
}
} // namespace

TypeRegistry TypeRegistry::build(std::span<const FileNode> files) {
    TypeRegistry registry;
    registry.add_files(files);
    return registry;
}
// Preserve file order when extending an existing registry with a diff.
void TypeRegistry::add_files(std::span<const FileNode> files) {
    for (const auto& file : files) {
        for (const auto& fn : file.functions) add_function(*this, fn);
        if (file.types)
            for (const auto& decl : *file.types) add_type(*this, decl);
    }
}

std::vector<std::string> TypeRegistry::hierarchy(const std::string& type) const {
    std::vector<std::string> stack{type};
    lapilli::OrderedSet<std::string> seen;
    while (!stack.empty()) {
        auto current = std::move(stack.back());
        stack.pop_back();
        if (seen.has(current)) continue;
        seen.add(current);
        if (const auto* parents = bases.get(current))
            stack.insert(stack.end(), parents->begin(), parents->end());
    }
    return seen.values();
}
bool TypeRegistry::is_self_or_ancestor(const std::string& type, const std::string& ancestor) const {
    return std::ranges::contains(hierarchy(type), ancestor);
}
// Resolve deferred factory calls at lookup time, after every file has been registered.
std::optional<FieldType> TypeRegistry::field_type(const std::string& type,
                                                  const std::string& field) const {
    for (const auto& current : hierarchy(type)) {
        const auto* fact = member(fields, current, field);
        if (!fact) continue;
        if (present(fact->type) || !present(fact->init_call)) return *fact;
        auto resolved = *fact;
        const auto result = resolve_free_return(*fact->init_call);
        resolved.type = result ? result->type : std::nullopt;
        return resolved;
    }
    return std::nullopt;
}
std::optional<ReturnType> TypeRegistry::resolve_free_return(const std::string& name) const {
    const auto* types = free_returns.get(name);
    if (!types || types->size() != 1) return std::nullopt;
    return ReturnType{*types->begin(), std::nullopt};
}
// Use the first overload that describes either a return type or a container element.
std::optional<ReturnType> TypeRegistry::resolve_return(const std::string& type,
                                                       const std::string& method) const {
    for (const auto& current : hierarchy(type)) {
        if (const auto* infos = member(methods, current, method)) {
            for (const auto& info : *infos) {
                const ReturnType result{nonempty(info.return_type),
                                        nonempty(info.return_element_type)};
                if (result.type || result.element_type) return result;
            }
        }
    }
    return std::nullopt;
}
std::vector<AnchorId> TypeRegistry::resolve_method(const std::string& type,
                                                   const std::string& method) const {
    return method_ids(*this, type, method, false);
}
std::vector<AnchorId> TypeRegistry::overridden_by(const std::string& type,
                                                  const std::string& method) const {
    return method_ids(*this, type, method, true);
}
std::vector<AnchorId> TypeRegistry::resolve_getter(const std::string& type,
                                                   const std::string& name) const {
    lapilli::OrderedSet<AnchorId> ids;
    for (const auto& current : hierarchy(type)) {
        if (const auto* entries = member(getters, current, name))
            for (const auto& id : *entries) ids.add(id);
    }
    return ids.values();
}
std::vector<MethodDefinition> TypeRegistry::method_definitions() const {
    std::vector<MethodDefinition> result;
    for (const auto& [type, by_name] : methods) {
        for (const auto& [name, infos] : by_name)
            for (const auto& info : infos) result.push_back({type, name, info.id});
    }
    return result;
}
} // namespace anatomia::graph
