#include "hash.hpp"

#include <algorithm>
#include <array>
#include <openssl/evp.h>
#include <openssl/sha.h>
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
}

std::expected<std::string, HashError> sha256_hex(std::string_view bytes) {
    std::array<unsigned char, SHA256_DIGEST_LENGTH> digest{};
    std::size_t length{};
    if (EVP_Q_digest(nullptr, "SHA256", nullptr, bytes.data(), bytes.size(),
                     digest.data(), &length) != 1 || length != digest.size()) {
        return std::unexpected(HashError::digest_failed);
    }
    constexpr char hex[] = "0123456789abcdef";
    std::string result;
    result.reserve(2 * digest.size());
    for (std::size_t i = 0; i < digest.size(); ++i) {
        result += hex[digest[i] >> 4];
        result += hex[digest[i] & 0xf];
    }
    return result;
}

std::expected<std::string, HashError> hash_function(std::string_view bytes) {
    auto result = sha256_hex(bytes);
    constexpr std::size_t anchor_hex_chars = 16;
    if (result) result->resize(anchor_hex_chars);
    return result;
}

std::expected<Anchors, HashError> make_anchors(
    std::string_view normalized, std::string_view signature, std::string_view location) {
    std::string input{normalized};
    input.append("|sig|").append(signature);
    auto structural = hash_function(input);
    if (!structural) return std::unexpected(structural.error());
    input.append("|file|").append(normalize_slashes(std::string{location}));
    auto id = hash_function(input);
    if (!id) return std::unexpected(id.error());
    return Anchors{std::move(*structural), std::move(*id)};
}
}
