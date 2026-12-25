#include "common/js/gzip.hpp"
#include "golden.hpp"

#include <cstdint>
#include <string>

namespace anatomia::js::test {
namespace {
std::string binary(const Json& bytes) {
    std::string result;
    for (const auto& byte : bytes) result += static_cast<char>(byte.get<std::uint8_t>());
    return result;
}

// Node gzip members, binary zeros, exact output limit, truncation and CRC.
void node_members() {
    const auto data = read("03/js.json");
    const auto bytes = binary(data.at("bytes"));
    auto zipped = binary(data.at("gzip"));
    LAPILLI_CHECK_EQ(gunzip(zipped, bytes.size()).value(), bytes);
    LAPILLI_CHECK_EQ(gunzip(zipped + zipped, bytes.size() * 2).value(), bytes + bytes);
    LAPILLI_CHECK_EQ(gunzip(zipped + zipped, bytes.size() * 2 - 1).error(),
                     GzipError::OutputTooLarge);
    LAPILLI_CHECK_EQ(gunzip(zipped + '\0', bytes.size()).value(), bytes);
    LAPILLI_CHECK_EQ(gunzip(zipped + 'x', bytes.size()).error(), GzipError::InvalidData);
    for (std::size_t n = 0; n < zipped.size(); ++n)
        LAPILLI_CHECK_EQ(gunzip(zipped.substr(0, n), bytes.size()).error(), GzipError::InvalidData);
    zipped.at(zipped.size() - 8) ^= 1;
    LAPILLI_CHECK_EQ(gunzip(zipped, bytes.size()).error(), GzipError::InvalidData);
}

// gzip empty and multi-block binary round trips, expansion rejected at the bound.
void binary_roundtrip() {
    LAPILLI_CHECK(gunzip(gzip({}).value(), 0).value().empty());
    std::string large;
    for (std::size_t i = 0; i < 150000; ++i) large += static_cast<char>(i % 256);
    const auto compressed = gzip(large);
    LAPILLI_CHECK_EQ(gunzip(*compressed, large.size()).value(), large);
    LAPILLI_CHECK_EQ(gunzip(*compressed, large.size() - 1).error(), GzipError::OutputTooLarge);
    LAPILLI_CHECK_EQ(gunzip(*compressed, 0).error(), GzipError::OutputTooLarge);
}

const lapilli::test::Register node_members_case{
    "Node gzip members, binary zeros, exact output limit, truncation and CRC", node_members};
const lapilli::test::Register binary_roundtrip_case{
    "gzip empty and multi-block binary round trips, expansion rejected at the bound",
    binary_roundtrip};
} // namespace
} // namespace anatomia::js::test
