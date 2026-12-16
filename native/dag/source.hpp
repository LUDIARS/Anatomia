#pragma once

#include "hash.hpp"
#include "signature.hpp"

namespace anatomia::dag {
enum class SourceError {
    encoding, size, parser, syntax, no_body, multiple, unsupported, depth, digest
};

struct SourceAnchor {
    NormalizedFunction normalized;
    Anchors anchors;
};

// One UTF-8 translation unit with exactly one supported function definition.
// All output owns its bytes. No disk access, parser state or partial IDs escape.
[[nodiscard]] std::expected<SourceAnchor, SourceError>
anchor_source(std::string_view source, std::string_view location);
}
