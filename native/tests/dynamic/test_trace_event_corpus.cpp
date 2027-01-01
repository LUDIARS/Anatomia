#include <lapilli/test/check.hpp>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <set>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept;

namespace {
namespace fs = std::filesystem;
constexpr auto kReplay = "exercise every trace event seed including nested corpus additions";
LAPILLI_TEST(kReplay) {
    std::set<fs::path> seeds;
    for (const auto& entry : fs::recursive_directory_iterator{"."}) {
        if (entry.is_directory()) continue;
        LAPILLI_CHECK(entry.is_regular_file());
        seeds.insert(entry.path().lexically_normal());
    }
    for (const auto* required : {"begin.seed",
                                 "end.seed",
                                 "enter.seed",
                                 "exit.seed",
                                 "extended.seed",
                                 "unknown.seed",
                                 "truncated.seed",
                                 "duplicate.seed",
                                 "primitive.seed",
                                 "array.seed",
                                 "bom.seed",
                                 "ill_formed.seed",
                                 "empty.seed",
                                 "bad_utf8.seed",
                                 "deep.seed",
                                 "nul_byte.seed",
                                 "non_ascii_key.seed",
                                 "surrogate.seed",
                                 "overflow.seed",
                                 "overflow_event.seed",
                                 "surrogate_zone.seed",
                                 "surrogate_duplicate.seed",
                                 "invalid_number.seed",
                                 "invalid_escape.seed"}) {
        LAPILLI_CHECK(seeds.contains(required));
    }
    for (const auto& path : seeds) {
        std::ifstream input{path, std::ios::binary};
        LAPILLI_CHECK(input.is_open());
        std::vector<std::uint8_t> bytes;
        char ch{};
        while (input.get(ch)) bytes.push_back(std::bit_cast<std::uint8_t>(ch));
        LAPILLI_CHECK(input.eof() && !input.bad());
        LAPILLI_CHECK_EQ(LLVMFuzzerTestOneInput(bytes.data(), bytes.size()), 0);
    }
}
} // namespace
