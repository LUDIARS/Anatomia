// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"
#include "dag/error.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::dag {
enum class HashError { digest_failed, missing_anchor, missing_file_hash, invalid_hex };

// Encode the complete digest as lowercase hexadecimal.
[[nodiscard]] Expected<std::string, HashError> sha256_hex(std::string_view bytes);

// Pair the path-independent structural hash with the file-scoped Anchor ID.
struct Anchors {
    std::string structural_hash;
    std::string id;
};

// Input is already encoded as Node UTF-8 bytes. No AST ownership or path lookup.
// Success always yields the first 64 digest bits as 16 lowercase hex digits.
[[nodiscard]] Expected<std::string, HashError> hash_function(std::string_view bytes);

// Combine the canonical body and signature, then add the normalized scope for the ID.
[[nodiscard]] Expected<Anchors, HashError> make_anchors(std::string_view normalized,
                                                        std::string_view signature,
                                                        std::string_view location);

// Assign signature_shape, structural_hash and id before releasing fn.body_ast.
// An omitted scope falls back to the function's file path. An empty scope is explicit.
[[nodiscard]] Expected<AnchorId, DagDiagnostic> assign_anchor_id(
    FunctionNode& fn, std::string_view normalized,
    std::optional<std::string_view> location_scope = std::nullopt);

} // namespace anatomia::dag
