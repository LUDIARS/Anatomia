#include "dynamic/protocol.hpp"

#include <lapilli/test/check.hpp>

#include <bit>
#include <fstream>
#include <iterator>
#include <type_traits>

namespace anatomia::dynamic {
namespace {
static_assert(std::is_same_v<decltype(decode_event), DecodeEvent>);
static_assert(std::is_same_v<decltype(encode_event), EncodeEvent>);

constexpr auto kWire = "TextDecoder JSON.parse and TextEncoder JSON.stringify match Node 22";
LAPILLI_TEST(kWire) {
    std::ifstream file("07/protocol.json", std::ios::binary);
    LAPILLI_CHECK(file.is_open());
    const auto cases = lapilli::json::parse(std::string{std::istreambuf_iterator<char>{file}, {}});
    LAPILLI_CHECK(cases.size() >= 31);
    for (const auto& item : cases) {
        const auto input = item.at("input").get<std::vector<std::uint8_t>>();
        const auto event = decode_event(std::as_bytes(std::span{input}));
        if (item.at("output").is_null()) {
            LAPILLI_CHECK(!event && event.error() == TraceError::Decode);
            continue;
        }
        LAPILLI_CHECK(event);
        LAPILLI_CHECK_EQ(event->index(), item.at("variant").get<std::size_t>());
        const auto encoded = encode_event(*event);
        LAPILLI_CHECK(encoded);
        std::string text;
        for (auto byte : *encoded) text.push_back(std::bit_cast<char>(byte));
        LAPILLI_CHECK_EQ(text, item.at("output").get<std::string>());
    }
}
} // namespace
} // namespace anatomia::dynamic
