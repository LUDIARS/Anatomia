#include "common/js/json_diagnostic.hpp"
#include "golden.hpp"

namespace anatomia::js::test {
namespace {
LAPILLI_TEST("JSON.parse names what it met and where") {
    const auto cases = read("js/json.json");
    LAPILLI_CHECK(cases.size() > 100);
    for (const auto& test : cases)
        LAPILLI_CHECK_EQ(json_syntax_error(text(test.at("text")), "not located"),
                         text(test.at("message")));
}
} // namespace
} // namespace anatomia::js::test
