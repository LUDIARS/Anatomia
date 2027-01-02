// Domain: delivery-surface
// @spec 大きさ
#pragma once

#include <portus/cbor.hpp>
#include <portus/json.hpp>

#include <cstddef>
#include <string>
#include <string_view>

namespace anatomia::service {

// Keeps one result below the size that a chain may carry. Lists stop where it runs out.
class Budget {
public:
    static constexpr std::size_t kBytes = 240 * 1024;
    static constexpr std::size_t kItems = 15'000;

    // Reserve room for the item, or leave the budget as it is.
    [[nodiscard]] bool take(const portus::Json& item) {
        const auto encoded = portus::cbor_encode(item);
        const auto items = count(item);
        if (!encoded.bytes || encoded.bytes->size() > bytes_ || items > items_) return false;
        bytes_ -= encoded.bytes->size();
        items_ -= items;
        return true;
    }

private:
    // Values and keys together.
    [[nodiscard]] static std::size_t count(const portus::Json& value) {
        std::size_t out = 1;
        for (const auto& item : value.items()) out += count(item);
        for (const auto& member : value.members()) out += 1 + count(member.second);
        return out;
    }

    std::size_t bytes_ = kBytes;
    std::size_t items_ = kItems;
};

// Cut a UTF-8 text to at most `most` characters.
[[nodiscard]] inline std::string cut(std::string_view text, std::size_t most) {
    std::size_t seen = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0U) != 0x80U && seen++ == most)
            return std::string(text.substr(0, i));
    }
    return std::string(text);
}

} // namespace anatomia::service
