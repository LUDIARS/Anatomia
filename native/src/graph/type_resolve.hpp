#pragma once

#include "common/types.hpp"

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace anatomia::graph {

// Receiver information for a member or an inferred container element.
struct FieldType {
    std::optional<std::string> type;
    OptionalNullable<std::string> element_type;
    std::optional<std::string> init_call;
};

// One overload and its return facts, preserving explicit nulls.
struct MethodInfo {
    AnchorId id{};
    OptionalNullable<std::string> return_type{};
    OptionalNullable<std::string> return_element_type{};
};

// Result of resolving a method or a factory call.
struct ReturnType {
    std::optional<std::string> type;
    std::optional<std::string> element_type;
};

// One method per overload in type and declaration order.
struct MethodDefinition {
    std::string type;
    std::string method;
    AnchorId id;
};

// Keep the insertion order of each Map and Set, including overloads of the same method.
struct TypeRegistry {
    template <class T>
    using Members = lapilli::OrderedMap<std::string, lapilli::OrderedMap<std::string, T>>;

    Members<std::vector<MethodInfo>> methods;
    lapilli::OrderedMap<std::string, std::vector<std::string>> bases;
    Members<FieldType> fields;
    lapilli::OrderedSet<std::string> known;
    Members<std::vector<AnchorId>> getters;
    lapilli::OrderedMap<std::string, lapilli::OrderedSet<std::string>> free_returns;

    // Build from scratch, or extend a value copy for a diff.
    [[nodiscard]] static TypeRegistry build(std::span<const FileNode> files);
    // Copy all nested indexes for independent augmentation.
    [[nodiscard]] TypeRegistry clone() const { return *this; }
    // Register functions before declarations in each file.
    void add_files(std::span<const FileNode> files);
    // Visit the receiver first and its bases in stack order, once per type.
    [[nodiscard]] std::vector<std::string> hierarchy(const std::string& type) const;
    // Check whether the repository owns a declaration or method on this type.
    [[nodiscard]] bool is_known_type(const std::string& type) const { return known.has(type); }
    // Test the receiver and all transitive bases, including abstract declarations.
    [[nodiscard]] bool is_self_or_ancestor(const std::string& type,
                                           const std::string& ancestor) const;
    // Resolve typed or factory-initialized fields and unique free-function returns.
    [[nodiscard]] std::optional<FieldType> field_type(const std::string& type,
                                                      const std::string& field) const;
    // Accept a factory return only when the known types agree.
    [[nodiscard]] std::optional<ReturnType> resolve_free_return(const std::string& name) const;
    // Find the first typed return or element in the hierarchy.
    [[nodiscard]] std::optional<ReturnType> resolve_return(const std::string& type,
                                                           const std::string& method) const;
    // Retain separate overloads, inherited methods and property accessors.
    [[nodiscard]] std::vector<AnchorId> resolve_method(const std::string& type,
                                                       const std::string& method) const;
    // Resolve only accessors declared as getters.
    [[nodiscard]] std::vector<AnchorId> resolve_getter(const std::string& type,
                                                       const std::string& name) const;
    // Collect matching method definitions from bases only.
    [[nodiscard]] std::vector<AnchorId> overridden_by(const std::string& type,
                                                      const std::string& method) const;
    // Enumerate overloads for dispatch analysis.
    [[nodiscard]] std::vector<MethodDefinition> method_definitions() const;
};

} // namespace anatomia::graph
