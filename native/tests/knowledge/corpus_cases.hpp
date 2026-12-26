#pragma once
#include "cases.hpp"

#include <bit>
#include <cstdint>
#include <set>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept;

namespace anatomia::knowledge::cases {
// Require the checked-in baseline and replay any later regression files as well.
inline void replay_projection_corpus(std::initializer_list<std::string_view> required) {
    std::set<std::filesystem::path> seeds;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(".")) {
        if (entry.is_directory()) continue;
        LAPILLI_CHECK(entry.is_regular_file());
        seeds.insert(entry.path().lexically_normal());
    }
    for (const auto name : required) LAPILLI_CHECK(seeds.contains(lapilli::fs::from_utf8(name)));
    LAPILLI_CHECK_EQ(LLVMFuzzerTestOneInput(nullptr, 0), 0);
    for (const auto& seed : seeds) {
        const auto bytes = read_bytes(seed);
        std::vector<std::uint8_t> input;
        input.reserve(bytes.size());
        for (const auto byte : bytes) input.push_back(std::bit_cast<std::uint8_t>(byte));
        LAPILLI_CHECK_EQ(LLVMFuzzerTestOneInput(input.data(), input.size()), 0);
    }
}
} // namespace anatomia::knowledge::cases
