#pragma once

#include <expected>
#include <string>
#include <string_view>

namespace anatomia::dag {
enum class HashError { digest_failed, missing_anchor, missing_file_hash, invalid_hex };

[[nodiscard]] std::expected<std::string, HashError> sha256_hex(std::string_view bytes);

struct Anchors {
    std::string structural_hash;
    std::string id;
};

// Input is already encoded as Node UTF-8 bytes. No AST ownership or path lookup.
// Success always yields the first 64 digest bits as 16 lowercase hex digits.
[[nodiscard]] std::expected<std::string, HashError> hash_function(std::string_view bytes);

[[nodiscard]] std::expected<Anchors, HashError> make_anchors(
    std::string_view normalized, std::string_view signature, std::string_view location);
}
