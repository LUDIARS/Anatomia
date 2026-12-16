#pragma once
#include <charconv>
#include <stdexcept>
#include <string>
#include <string_view>

namespace anatomia::dag::fixture {
inline std::string decode(std::string_view hex) {
    if (hex == "-") return {};
    if (hex.size() % 2 != 0) throw std::runtime_error("odd hex length");
    std::string bytes;
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        unsigned value{};
        const auto start = hex.data() + i;
        const auto parsed = std::from_chars(start, start + 2, value, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != start + 2) throw std::runtime_error("hex");
        bytes.push_back(static_cast<char>(value));
    }
    return bytes;
}
}
