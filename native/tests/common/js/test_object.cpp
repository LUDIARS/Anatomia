#include "common/js/object.hpp"
#include "golden.hpp"

#include <cstddef>

namespace anatomia::js::test {
namespace {
// JSON.stringify index ordering preserves non-index insertion order at every depth.
void json_order() {
    const auto data = read("03/js.json");
    auto object = Json::object();
    std::size_t index = 0;
    for (const auto& key : data.at("keys")) object.emplace(text(key), index++);
    auto value = Json::array({object, Json{{"nested", object}}});
    const auto expected = text(data.at("ordered"));
    LAPILLI_CHECK(lapilli::json::stringify(value) != expected);
    order_keys(value);
    LAPILLI_CHECK_EQ(lapilli::json::stringify(value), expected);
    order_keys(value);
    LAPILLI_CHECK_EQ(lapilli::json::stringify(value), expected);
}
// Canonical array indices stop below 2^32 - 1.
void index_boundaries() {
    LAPILLI_CHECK(is_array_index("0"));
    LAPILLI_CHECK(is_array_index("4294967294"));
    for (const auto* invalid :
         {"", "00", "-0", "+1", "1e2", " 1", "4294967295", "4294967296", "９"})
        LAPILLI_CHECK(!is_array_index(invalid));
}

const lapilli::test::Register json_order_case{
    "JSON.stringify index ordering preserves non-index insertion order at every depth", json_order};
const lapilli::test::Register index_boundaries_case{"Canonical array indices stop below 2^32 - 1",
                                                    index_boundaries};
} // namespace
} // namespace anatomia::js::test
