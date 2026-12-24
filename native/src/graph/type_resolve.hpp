// Domain: static-anatomy
#pragma once

#include "common/types.hpp"

#include <optional>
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
};

} // namespace anatomia::graph
