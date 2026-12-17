#pragma once

#include "hash.hpp"
#include <cstdint>
#include <span>
#include "signature.hpp"

namespace anatomia::dag {
enum class SourceError {
    encoding, size, parser, syntax, no_body, multiple, unsupported, depth, digest
};

struct SourceAnchor {
    NormalizedFunction normalized;
    Anchors anchors;
    std::uint32_t start_line;
    std::string signature_text{}; // Node extractSignature, distinct from normalized.signature
};

using TranslationUnit = std::vector<SourceAnchor>;

// Preserve extraction order and duplicates. Unsupported definitions or syntax
// errors invalidate the whole result, never return a plausible partial index.
[[nodiscard]] std::expected<TranslationUnit, SourceError>
anchor_unit(std::string_view source, std::string_view location);

// Strict, complete and independent free definitions for the read-only gate.
[[nodiscard]] std::expected<TranslationUnit, SourceError>
anchor_verify_unit(std::string_view source, std::string_view location);

// End rows belong to the same definitions and parse as the returned IDs.
struct LocatedUnit {
    TranslationUnit functions;
    std::vector<std::uint32_t> ends;
};
[[nodiscard]] std::expected<LocatedUnit, SourceError>
located_verify_unit(std::string_view source, std::string_view location);

// Search-only result. Never supplied to the analysis or verify cache.
struct GraphUnit {
    LocatedUnit located;
    std::vector<std::vector<std::string>> calls;
};
[[nodiscard]] std::expected<GraphUnit, SourceError>
graph_unit(std::string_view source, std::string_view location);

enum class Lookup { find, qualified };
[[nodiscard]] std::expected<std::vector<std::size_t>, SourceError>
lookup(std::span<const SourceAnchor> functions, std::string_view name, Lookup mode);

// One UTF-8 translation unit with exactly one supported function definition.
// All output owns its bytes. No disk access, parser state or partial IDs escape.
[[nodiscard]] std::expected<SourceAnchor, SourceError>
anchor_source(std::string_view source, std::string_view location);
}
