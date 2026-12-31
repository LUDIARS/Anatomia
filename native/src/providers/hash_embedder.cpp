// @spec 実 LLM / embedder（任意）
#include "providers/hash_embedder.hpp"

#include "common/js/text.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>

namespace anatomia::providers {
namespace {
constexpr double kDefaultDim = 256;
// new Array(n) accepts unsigned 32-bit lengths only.
constexpr double kMaxArrayLength = 4294967295.0;

bool word_char(char ch) {
    return (ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '_';
}

// Lowercase before splitting: two non-ASCII letters (U+0130, U+212A) become ASCII words.
std::string lowercase(std::string_view text) {
    const auto valid = lapilli::text::sanitize_utf8(text);
    auto lower = js::to_lower(valid);
    return lower ? std::move(*lower) : lapilli::text::ascii_lower(valid);
}

std::vector<double> embed_one(std::string_view text, std::size_t dim) {
    std::vector<double> counts(dim);
    // Tokens are ASCII, so the bytes of each token are its UTF-16 code units.
    const auto lower = lowercase(text);
    for (std::size_t at = 0; at < lower.size();) {
        if (!word_char(lower.at(at))) {
            ++at;
            continue;
        }
        std::uint32_t hash = 0x811c9dc5U; // FNV-1a
        for (; at < lower.size() && word_char(lower.at(at)); ++at) {
            const auto mixed = hash ^ static_cast<unsigned char>(lower.at(at));
            hash = static_cast<std::uint32_t>((std::uint64_t{mixed} * 0x01000193U) & 0xffffffffU);
        }
        counts.at(hash % dim) += 1;
    }
    return counts;
}
} // namespace

EmbeddingClient create_hash_embedder(double dim) {
    const double length = dim > 0 ? dim : kDefaultDim;
    return [length](std::span<const std::string> texts)
               -> ProviderResult<std::vector<std::vector<double>>> {
        std::vector<std::vector<double>> vectors;
        if (texts.empty()) return vectors;
        if (!lapilli::js_math::js_is_integer(length) || length > kMaxArrayLength)
            return Unexpected{ProviderFailure{ProviderError::Embedding, "Invalid array length"}};
        vectors.reserve(texts.size());
        for (const auto& text : texts)
            vectors.push_back(embed_one(text, static_cast<std::size_t>(length)));
        return vectors;
    };
}
} // namespace anatomia::providers
