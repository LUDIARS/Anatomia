#include "json_order.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string_view>
#include <vector>

namespace anatomia::cache {
namespace {
std::uint32_t index_of(std::string_view key) {
    constexpr auto kOrdinary = std::numeric_limits<std::uint32_t>::max();
    if (key.empty() || (key.size() > 1 && key.front() == '0')) return kOrdinary;
    std::uint32_t number = 0;
    const auto* end = key.data() + key.size();
    const auto parsed = std::from_chars(key.data(), end, number);
    return parsed.ec == std::errc{} && parsed.ptr == end ? number : kOrdinary;
}
} // namespace

// Apply JavaScript property enumeration recursively to arrays and nested objects.
lapilli::Json ordered_json(const lapilli::Json& input) {
    if (input.is_array()) {
        auto result = lapilli::Json::array();
        for (const auto& entry : input) result.push_back(ordered_json(entry));
        return result;
    }
    if (!input.is_object()) return input;
    std::vector<lapilli::Json::const_iterator> keys;
    keys.reserve(input.size());
    for (auto it = input.begin(); it != input.end(); ++it) keys.push_back(it);
    std::stable_sort(keys.begin(), keys.end(), [](const auto& a, const auto& b) {
        return index_of(a.key()) < index_of(b.key());
    });
    auto result = lapilli::Json::object();
    for (const auto& it : keys) result[it.key()] = ordered_json(*it);
    return result;
}
} // namespace anatomia::cache
