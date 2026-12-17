#pragma once
#include "source.hpp"
#include <map>

namespace anatomia::dag {
// Raw spelling and UTF-16 column are occurrence metadata, never hash inputs.
struct TypeScriptDefinition {
    SourceAnchor anchor;
    std::uint32_t start_column;
    std::string raw_signature;
};

// The range includes nested definitions owned by the nearest class.
// The direct bases and owner are lookup metadata, never Merkle children.
struct TypeScriptClass {
    std::string name;
    std::vector<std::string> bases;
    std::size_t first, count;
};

struct TypeScriptFile {
    std::vector<TypeScriptDefinition> items;
    std::vector<TypeScriptClass> classes;
};

[[nodiscard]] std::expected<TypeScriptFile, SourceError>
typescript_file(std::string_view source, std::string_view location);

class TypeScriptRegistry {
    using Names = std::vector<std::string>;
    std::map<std::string, Names> bases;
    std::map<std::string, std::map<std::string, Names>> methods;
public:
    void add(const TypeScriptFile& file);
    [[nodiscard]] Names resolve_method(const std::string& type, const std::string& method) const;
};

[[nodiscard]] std::expected<std::vector<TypeScriptDefinition>, SourceError>
typescript_definitions(std::string_view source, std::string_view location);

// One TypeScript source. Functions, methods, nested definitions and callbacks.
// Never return a partial translation unit.
[[nodiscard]] std::expected<TranslationUnit, SourceError>
typescript_unit(std::string_view source, std::string_view location);
}
