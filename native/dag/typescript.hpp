#pragma once
#include "source.hpp"

namespace anatomia::dag {
// Raw spelling and UTF-16 column are occurrence metadata, never hash inputs.
struct TypeScriptDefinition {
    SourceAnchor anchor;
    std::uint32_t start_column;
    std::string raw_signature;
};

[[nodiscard]] std::expected<std::vector<TypeScriptDefinition>, SourceError>
typescript_definitions(std::string_view source, std::string_view location);

// One TypeScript source. Functions, methods, nested definitions and callbacks.
// Never return a partial translation unit.
[[nodiscard]] std::expected<TranslationUnit, SourceError>
typescript_unit(std::string_view source, std::string_view location);
}
