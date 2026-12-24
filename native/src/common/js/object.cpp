#include "common/js/object.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <limits>
#include <system_error>
#include <utility>
#include <vector>

namespace anatomia::js {
namespace {
constexpr auto kNotIndex = std::numeric_limits<std::uint32_t>::max();

std::uint32_t index_of(std::string_view key) noexcept {
    if (key.empty() || (key.size() > 1 && key.front() == '0')) return kNotIndex;
    std::uint32_t index = 0;
    const auto* end = key.data() + key.size();
    const auto result = std::from_chars(key.data(), end, index);
    return result.ec == std::errc{} && result.ptr == end ? index : kNotIndex;
}

void order_object(lapilli::Json& object) {
    struct Entry {
        std::uint32_t index;
        lapilli::Json::iterator item;
    };
    std::vector<Entry> entries;
    entries.reserve(object.size());
    for (auto it = object.begin(); it != object.end(); ++it)
        entries.push_back({index_of(it.key()), it});
    if (std::ranges::is_sorted(entries, {}, &Entry::index)) return;
    std::ranges::stable_sort(entries, {}, &Entry::index);
    auto ordered = lapilli::Json::object();
    for (const auto& entry : entries)
        ordered.emplace(entry.item.key(), std::move(entry.item.value()));
    object.swap(ordered);
}
} // namespace

bool is_array_index(std::string_view key) noexcept { return index_of(key) != kNotIndex; }

// Visit children only after reordering their parent so no pending pointer is invalidated.
void order_keys(lapilli::Json& value) {
    std::vector<lapilli::Json*> pending{&value};
    while (!pending.empty()) {
        auto& current = *pending.back();
        pending.pop_back();
        if (current.is_object()) order_object(current);
        if (current.is_structured()) {
            for (auto& child : current)
                if (child.is_structured()) pending.push_back(&child);
        }
    }
}
} // namespace anatomia::js
