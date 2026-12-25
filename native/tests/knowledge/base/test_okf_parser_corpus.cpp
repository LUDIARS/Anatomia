#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <bit>
#include <cstdint>
#include <filesystem>
#include <set>
#include <vector>
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept;
namespace {
constexpr auto kReplay = "replay every OKF seed and the empty byte stream";
LAPILLI_TEST(kReplay) {
    std::set<std::filesystem::path> paths;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(".")) {
        if (entry.is_directory()) continue;
        LAPILLI_CHECK(entry.is_regular_file());
        paths.insert(entry.path().lexically_normal());
    }
    for (const auto* file :
         {"authored.seed", "invalid.seed", "generated.seed", "foreign.seed", "scene.seed",
          "domain.seed", "annotation.seed", "unfinished.seed", "unicode.seed"})
        LAPILLI_CHECK(paths.contains(file));
    LAPILLI_CHECK_EQ(LLVMFuzzerTestOneInput(nullptr, 0), 0);
    for (const auto& path : paths) {
        const auto bytes = lapilli::fs::read_file_or_throw(path, 0x1fffffe8);
        std::vector<std::uint8_t> input;
        for (char ch : bytes) input.push_back(std::bit_cast<std::uint8_t>(ch));
        LAPILLI_CHECK_EQ(LLVMFuzzerTestOneInput(input.data(), input.size()), 0);
    }
}
} // namespace
