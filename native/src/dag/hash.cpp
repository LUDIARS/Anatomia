// Domain: static-anatomy
#include "hash.hpp"

#include "normalize.hpp"

#include <lapilli/crypto.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::dag {
namespace {
// Keep the exact order of src/fs/repo-path.ts, including the single-root exception.
std::string normalize_slashes(std::string path) {
    std::ranges::replace(path, '\\', '/');
    if (path == "/") return path;
    if (path.starts_with("./")) path.erase(0, 2);
    while (path.ends_with('/')) path.pop_back();
    return path;
}
} // namespace

Expected<std::string, HashError> sha256_hex(std::string_view bytes) {
    try {
        return lapilli::crypto::sha256_hex(bytes);
    } catch (const lapilli::crypto::CryptoError&) {
        return Unexpected(HashError::digest_failed);
    }
}

Expected<std::string, HashError> hash_function(std::string_view bytes) {
    auto result = sha256_hex(bytes);
    constexpr std::size_t anchor_hex_chars = 16;
    if (result) result->resize(anchor_hex_chars);
    return result;
}

Expected<Anchors, HashError> make_anchors(std::string_view normalized, std::string_view signature,
                                          std::string_view location) {
    std::string input{normalized};
    input.append("|sig|").append(signature);
    auto structural = hash_function(input);
    if (!structural) return Unexpected(structural.error());
    input.append("|file|").append(normalize_slashes(std::string{location}));
    auto id = hash_function(input);
    if (!id) return Unexpected(id.error());
    return Anchors{std::move(*structural), std::move(*id)};
}

Expected<AnchorId, DagDiagnostic> assign_anchor_id(FunctionNode& fn, std::string_view normalized,
                                                   std::optional<std::string_view> location_scope) {
    if (!fn.body_ast) {
        return Unexpected{
            DagDiagnostic{DagError::MissingBody,
                          "assignAnchorId: bodyAst already released for \"" + fn.name + "\""}};
    }
    auto shape = normalize_signature_shape(*fn.body_ast);
    auto anchors =
        make_anchors(normalized, shape, location_scope.value_or(fn.source_range.file_path));
    if (!anchors) return Unexpected{DagDiagnostic{DagError::DigestFailed, "SHA-256 failed"}};
    fn.signature_shape = std::move(shape);
    fn.structural_hash = std::move(anchors->structural_hash);
    fn.id = AnchorId{std::move(anchors->id)};
    return *fn.id;
}
} // namespace anatomia::dag
