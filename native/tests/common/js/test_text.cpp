#include "common/js/text.hpp"
#include "golden.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <string>
#include <vector>

namespace anatomia::js::test {
namespace {
// Node 22 UTF-16 order, case, NFC, NFD, NFKC, NFKD and every en-US comparison.
void unicode_matrix() {
    const auto data = read("js/text.json");
    LAPILLI_CHECK_EQ(data.at("locale"), "en-US");
    const auto& cases = data.at("strings");
    LAPILLI_CHECK_EQ(cases.size(), 68U);
    std::vector<std::string> inputs;
    for (const auto& row : cases) {
        const auto& input = text(row.at("input"));
        inputs.push_back(input);
        LAPILLI_CHECK_EQ(lapilli::text::js_length(input), row.at("length"));
        LAPILLI_CHECK_EQ(to_lower(input).value(), text(row.at("lower")));
        LAPILLI_CHECK_EQ(normalize_nfc(input).value(), text(row.at("NFC")));
        LAPILLI_CHECK_EQ(normalize_nfd(input).value(), text(row.at("NFD")));
        LAPILLI_CHECK_EQ(normalize_nfkc(input).value(), text(row.at("NFKC")));
        LAPILLI_CHECK_EQ(normalize_nfkd(input).value(), text(row.at("NFKD")));
        LAPILLI_CHECK_EQ(row.at("compare").size(), cases.size());
        std::size_t index = 0;
        for (const auto& other : cases) {
            const auto compared = locale_compare(input, text(other.at("input")));
            LAPILLI_CHECK_EQ(compared.value(), row.at("compare").at(index));
            ++index;
        }
    }
    std::ranges::sort(
        inputs, [](const auto& a, const auto& b) { return lapilli::text::js_compare(a, b) < 0; });
    LAPILLI_CHECK_EQ(inputs, data.at("sortedUTF16").get<std::vector<std::string>>());
}

// Invalid UTF-8 never silently compares equal or normalizes to U+FFFD.
void invalid_utf8() {
    const std::string bad{"\xed\xa0\x80"};
    LAPILLI_CHECK_EQ(normalize_nfkc(bad).error(), TextError::InvalidEncoding);
    LAPILLI_CHECK_EQ(to_lower(bad).error(), TextError::InvalidEncoding);
    LAPILLI_CHECK_EQ(locale_compare({}, bad).error(), TextError::InvalidEncoding);
    LAPILLI_CHECK_EQ(locale_compare(bad, {}).error(), TextError::InvalidEncoding);
}

const lapilli::test::Register unicode_matrix_case{
    "Node 22 UTF-16 order, case, NFC, NFD, NFKC, NFKD and every en-US comparison", unicode_matrix};
const lapilli::test::Register invalid_utf_case8{
    "Invalid UTF-8 never silently compares equal or normalizes to U+FFFD", invalid_utf8};
} // namespace
} // namespace anatomia::js::test
