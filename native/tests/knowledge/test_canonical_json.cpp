#include "cases.hpp"
#include "knowledge/canonical_json.hpp"

#include <array>
#include <limits>

namespace anatomia::knowledge {
namespace {
constexpr auto kJsonBytes = "Node UTF-16 key order, escaped bytes and Number formatting";
LAPILLI_TEST(kJsonBytes) {
    const auto data = cases::node_fixture();
    for (const auto& fixture : data.at("canonical")) {
        const auto& input = fixture.at("input");
        const auto before = lapilli::json::stringify(input);
        const auto result = canonical_json(input);
        LAPILLI_CHECK(result);
        LAPILLI_CHECK_EQ(*result, fixture.at("bytes").get<std::string>());
        LAPILLI_CHECK_EQ(before, lapilli::json::stringify(input));
    }
    LAPILLI_CHECK_EQ(canonical_json(-0.0).value(), "0");
}

constexpr auto kRejected = "non-finite and non-plain values cannot enter a transaction digest";
LAPILLI_TEST(kRejected) {
    const auto errors = cases::node_fixture().at("invalid");
    const auto infinity = std::numeric_limits<double>::infinity();
    const std::array<Json, 5> inputs = {std::numeric_limits<double>::quiet_NaN(), infinity,
                                        -infinity, Json::binary({}), Json::value_t::discarded};
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        const auto result = canonical_json(Json::array({inputs[i]}));
        LAPILLI_CHECK(!result);
        LAPILLI_CHECK_EQ(result.error().message, errors.at(i).get<std::string>());
    }
}
} // namespace
} // namespace anatomia::knowledge
