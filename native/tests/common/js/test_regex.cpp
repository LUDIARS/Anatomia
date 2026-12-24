#include "common/js/regex.hpp"
#include "golden.hpp"

#include <lapilli/text.hpp>

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

namespace anatomia::js::test {
namespace {
std::u16string units(const Json& array) {
    std::u16string output;
    for (const auto& unit : array) output += static_cast<char16_t>(unit.get<std::uint16_t>());
    return output;
}

std::u16string expected_text(const Json& value) {
    if (value.is_object()) return units(value.at("utf16"));
    return lapilli::text::to_utf16(text(value));
}

void check_hit(const RegexMatch& match, const Json& expected) {
    LAPILLI_CHECK_EQ(match.index, expected.at(0));
    LAPILLI_CHECK_EQ(match.text, expected_text(expected.at(1)));
    LAPILLI_CHECK_EQ(match.captures.size() + 2, expected.size());
    std::size_t index = 2;
    for (const auto& actual : match.captures) {
        const auto& capture = expected.at(index);
        ++index;
        LAPILLI_CHECK_EQ(actual.has_value(), !capture.is_null());
        if (actual) LAPILLI_CHECK_EQ(*actual, expected_text(capture));
    }
}

// matchAll advances after an empty global match, unlike RegExp.exec.
std::size_t next_index(const std::string& input, std::size_t pos, bool unicode) {
    if (!unicode) return pos + 1;
    const auto value = lapilli::text::to_utf16(input);
    if (pos + 1 < value.size() && value[pos] >= 0xD800 && value[pos] <= 0xDBFF &&
        value[pos + 1] >= 0xDC00 && value[pos + 1] <= 0xDFFF)
        return pos + 2;
    return pos + 1;
}

// Require the final global miss, checking lastIndex and every preceding hit in order.
std::size_t check_input(Regex& regex, const std::string& input, const Json& hits,
                        const std::string& flags) {
    const bool global = flags.contains('g');
    const bool unicode = flags.contains('u') || flags.contains('v');
    regex.set_last_index(0);
    std::size_t count = 0;
    do {
        const auto result = regex.exec(input);
        LAPILLI_CHECK(result.has_value());
        if (!*result) {
            LAPILLI_CHECK_EQ(regex.last_index(), 0U);
            break;
        }
        const auto& hit = **result;
        check_hit(hit, hits.at(count));
        ++count;
        const auto end = hit.index + hit.text.size();
        LAPILLI_CHECK_EQ(regex.last_index(), global || flags.contains('y') ? end : 0U);
        if (global && hit.text.empty()) regex.set_last_index(next_index(input, end, unicode));
    } while (global);
    LAPILLI_CHECK_EQ(count, hits.size());
    return count;
}

struct Counts {
    std::size_t matches = 0;
    std::size_t positives = 0;
    std::size_t literals = 0;
};

// Expand the sparse positive rows, testing every omitted input for a miss.
void check_pattern(const Json& row, const Json& inputs, Counts& totals) {
    const auto& pattern = text(row.at("pattern"));
    const auto& flags = text(row.at("flags"));
    totals.literals += row.at("locations").size();
    auto regex = Regex::compile(pattern, flags);
    if (!regex) throw lapilli::test::Failure{pattern + ": " + regex.error().message};
    const auto& expected = row.at("matches");
    const auto empty = Json::array();
    std::size_t next = 0;
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        const bool positive = next < expected.size() && expected.at(next).at(0) == i;
        try {
            const auto& hits = positive ? expected.at(next).at(1) : empty;
            const auto count = check_input(*regex, text(inputs.at(i)), hits, flags);
            if (count > 0) ++totals.positives;
            totals.matches += count;
        } catch (const std::exception& error) {
            throw lapilli::test::Failure{pattern + "/" + flags + " input " + std::to_string(i) +
                                         ": " + error.what()};
        }
        if (positive) ++next;
    }
    LAPILLI_CHECK_EQ(next, expected.size());
}

// All TypeScript literals by all inputs, including misses and each UTF-16 capture.
void literal_matrix() {
    const auto data = read("js/regex.json");
    const auto& patterns = data.at("patterns");
    const auto& inputs = data.at("inputs");
    LAPILLI_CHECK_EQ(patterns.size(), 308U);
    LAPILLI_CHECK_EQ(inputs.size(), 1500U);
    Counts totals;
    for (const auto& row : patterns) check_pattern(row, inputs, totals);
    LAPILLI_CHECK_EQ(totals.matches, 77815U);
    LAPILLI_CHECK_EQ(totals.positives, 42768U);
    LAPILLI_CHECK_EQ(totals.literals, 564U);
}

// Node 22 SyntaxError messages and canonical flag order.
void syntax_messages() {
    const auto extra = read("03/js.json");
    LAPILLI_CHECK_EQ(extra.at("errors").size(), 39U);
    for (const auto& row : extra.at("errors")) {
        const auto regex = Regex::compile(text(row.at("pattern")), text(row.at("flags")));
        LAPILLI_CHECK(!regex);
        const auto& message = text(row.at("message"));
        LAPILLI_CHECK_EQ(regex.error().message, message);
        LAPILLI_CHECK_EQ(regex.error().code, message.starts_with("Invalid flags")
                                                 ? RegexErrorCode::InvalidFlags
                                                 : RegexErrorCode::InvalidPattern);
    }
}

// Template tokens, callback literals, split captures and lastIndex against Node 22.
void replacement_and_split() {
    const auto data = read("03/js.json");
    LAPILLI_CHECK_EQ(data.at("operations").size(), 14U);
    for (const auto& row : data.at("operations")) {
        auto regex = Regex::compile(text(row.at("pattern")), text(row.at("flags")));
        LAPILLI_CHECK(regex);
        const auto& input = text(row.at("input"));
        regex->set_last_index(1);
        const auto parts = regex->split(input, row.at("limit").get<std::uint32_t>());
        LAPILLI_CHECK_EQ(regex->last_index(), row.at("afterSplit"));
        LAPILLI_CHECK_EQ(parts.value().size(), row.at("split").size());
        for (std::size_t i = 0; i < parts->size(); ++i) {
            const auto& expected = row.at("split").at(i);
            LAPILLI_CHECK_EQ(parts->at(i).has_value(), !expected.is_null());
            if (!expected.is_null()) LAPILLI_CHECK_EQ(*parts->at(i), units(expected));
        }
        const auto result = regex->replace(input, text(row.at("replacement")));
        LAPILLI_CHECK_EQ(result.value(), units(row.at("replaced")));
        LAPILLI_CHECK_EQ(regex->last_index(), row.at("afterReplace"));
        regex->set_last_index(1);
        const auto callback =
            regex->replace(input, [](const RegexMatch& hit) { return u"<$&" + hit.text + u">"; });
        LAPILLI_CHECK_EQ(callback.value(), units(row.at("callback")));
    }
}

// Sticky vs plain lastIndex, move ownership and undefined vs empty named groups.
void match_state() {
    auto regex = Regex::compile("(?<missing>a)?(?<empty>b*)c", "gy");
    LAPILLI_CHECK(regex);
    LAPILLI_CHECK(!regex->test("😀c").value());
    regex->set_last_index(2);
    auto moved = std::move(regex).value();
    const auto result = moved.exec("😀c");
    LAPILLI_CHECK(result && *result);
    LAPILLI_CHECK_EQ(moved.last_index(), 3U);
    const auto& hit = **result;
    LAPILLI_CHECK_EQ(hit.index, 2U);
    LAPILLI_CHECK(hit.groups.has("missing") && !*hit.groups.get("missing"));
    LAPILLI_CHECK(hit.groups.has("empty") && *hit.groups.get("empty") == u"");
    moved.set_last_index(std::numeric_limits<std::size_t>::max());
    LAPILLI_CHECK(!moved.test("c").value());
    LAPILLI_CHECK_EQ(moved.last_index(), 0U);
    moved = Regex::compile("c").value();
    moved.set_last_index(42);
    LAPILLI_CHECK(moved.test("c").value());
    LAPILLI_CHECK_EQ(moved.last_index(), 42U);
}

// Budget exhaustion is not a miss and does not poison the compiled expression.
void timeout_budget() {
    auto regex = Regex::compile("^(a+)+$");
    LAPILLI_CHECK(regex);
    const auto result = regex->test(std::string(48, 'a') + '!');
    LAPILLI_CHECK(!result);
    LAPILLI_CHECK_EQ(result.error().code, RegexErrorCode::Timeout);
    LAPILLI_CHECK(regex->test("aaa").value());
}

const lapilli::test::Register literal_matrix_case{
    "All TypeScript literals by all inputs, including misses and each UTF-16 capture",
    literal_matrix};
const lapilli::test::Register syntax_messages_case{
    "Node 22 SyntaxError messages and canonical flag order", syntax_messages};
const lapilli::test::Register replacement_and_split_case{
    "Template tokens, callback literals, split captures and lastIndex against Node 22",
    replacement_and_split};
const lapilli::test::Register match_state_case{
    "Sticky vs plain lastIndex, move ownership and undefined vs empty named groups", match_state};
const lapilli::test::Register timeout_budget_case{
    "Budget exhaustion is not a miss and does not poison the compiled expression", timeout_budget};
} // namespace
} // namespace anatomia::js::test
