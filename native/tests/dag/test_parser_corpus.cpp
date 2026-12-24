// Domain: static-anatomy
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

constexpr auto kSeedReplay = "replay every parser seed through the real four-language entry point";
// Fail for a missing baseline seed and include every newly added file on the next run.
LAPILLI_TEST(kSeedReplay) {
    std::set<fs::path> paths;
    for (const auto& entry : fs::recursive_directory_iterator{"."}) {
        if (entry.is_directory()) continue;
        LAPILLI_CHECK(entry.is_regular_file());
        paths.insert(entry.path().lexically_normal());
    }
    for (const auto* name : {"empty.seed", "cpp_raw.seed", "c_sharp.seed", "typescript.seed",
                             "tsx.seed", "recovery.seed", "unicode.seed"}) {
        LAPILLI_CHECK(paths.contains(name));
    }
    for (const auto& path : paths) {
        std::ifstream file{path, std::ios::binary};
        LAPILLI_CHECK(file.is_open());
        std::vector<std::uint8_t> input;
        char byte{};
        while (file.get(byte)) input.push_back(std::bit_cast<std::uint8_t>(byte));
        LAPILLI_CHECK(file.eof() && !file.bad());
        LAPILLI_CHECK_EQ(LLVMFuzzerTestOneInput(input.data(), input.size()), 0);
    }
}
} // namespace
