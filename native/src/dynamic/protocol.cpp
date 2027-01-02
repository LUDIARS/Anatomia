#include "dynamic/protocol.hpp"

#include "dynamic/event_fields.hpp"
#include "dynamic/wire_text.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <bit>
#include <charconv>
#include <limits>
#include <type_traits>
#include <utility>

namespace anatomia::dynamic {
namespace {

constexpr std::string_view tag(TraceEventType type) noexcept {
    switch (type) {
        case TraceEventType::FrameBegin: return "frame_begin";
        case TraceEventType::FrameEnd: return "frame_end";
        case TraceEventType::ZoneEnter: return "zone_enter";
        case TraceEventType::ZoneExit: return "zone_exit";
    }
    return {};
}

std::optional<TraceEventType> read_tag(const Json& value) {
    const auto it = value.find("type");
    if (it == value.end() || !it->is_string()) return std::nullopt;
    using Type = TraceEventType;
    for (auto type : {Type::FrameBegin, Type::FrameEnd, Type::ZoneEnter, Type::ZoneExit}) {
        if (it->get_ref<const std::string&>() == tag(type)) return type;
    }
    return std::nullopt;
}

double number(const Json& value, std::string_view key) {
    const auto it = value.find(key);
    return it == value.end() ? std::numeric_limits<double>::quiet_NaN()
                             : lapilli::json::js_number_value(*it);
}

std::string anchor(const Json& value) {
    const auto it = value.find("anchorId");
    if (it == value.end()) return "undefined";
    if (it->is_string()) return it->get<std::string>();
    return lapilli::json::stringify(*it);
}

// Wire extensions can contain indexed properties. Preserve the insertion order of all other
// properties and of array elements. Sorting iterators avoids comparing or copying JSON subtrees.
std::uint32_t rank_key(std::string_view key) {
    constexpr auto kLast = std::numeric_limits<std::uint32_t>::max();
    if (key.empty() || (key.front() == '0' && key.size() != 1)) return kLast;
    // The integer parser accepts ASCII only. UTF-8 property names are ordinary JS keys.
    if (!std::ranges::all_of(key, [](char c) { return c >= '0' && c <= '9'; })) return kLast;
    std::uint32_t index{};
    const auto* end = key.data() + key.size();
    const auto parsed = std::from_chars(key.data(), end, index);
    return parsed.ec == std::errc{} && parsed.ptr == end ? index : kLast;
}

void order_members(Json& value) {
    std::vector<Json::iterator> keys;
    for (auto it = value.begin(); it != value.end(); ++it) keys.push_back(it);
    auto before = [](const auto& a, const auto& b) {
        return rank_key(a.key()) < rank_key(b.key());
    };
    if (!std::ranges::is_sorted(keys, before)) {
        std::stable_sort(keys.begin(), keys.end(), before);
        Json reordered = Json::object();
        auto& members = reordered.get_ref<Json::object_t&>();
        for (auto it : keys) members.emplace_back(it.key(), std::move(*it));
        value = std::move(reordered);
    }
}

void order_wire_records(Json& root) {
    std::vector<Json*> pending{&root};
    while (!pending.empty()) {
        auto& value = *pending.back();
        pending.pop_back();
        if (value.is_object()) order_members(value);
        for (auto& item : value) {
            if (item.is_structured()) pending.push_back(&item);
        }
    }
}

TraceEvent unpack(Json value) {
    const auto type = read_tag(value);
    // Extended objects and non-canonical key order must round-trip verbatim.
    if (!type || value.size() != 3 || value.begin().key() != "type" ||
        std::prev(value.end()).key() != "timestampUs" || !value.at("timestampUs").is_number()) {
        return value;
    }
    const double time = number(value, "timestampUs");
    if (value.contains("frameId") && value.at("frameId").is_number()) {
        const double frame = number(value, "frameId");
        if (*type == TraceEventType::FrameBegin) return FrameBeginEvent{frame, time};
        if (*type == TraceEventType::FrameEnd) return FrameEndEvent{frame, time};
    }
    if (value.contains("anchorId") && value.at("anchorId").is_string()) {
        if (*type == TraceEventType::ZoneEnter) return ZoneEnterEvent{anchor(value), time};
        if (*type == TraceEventType::ZoneExit) return ZoneExitEvent{anchor(value), time};
    }
    return value;
}

Json pack(const auto& event) {
    using Event = std::remove_cvref_t<decltype(event)>;
    if constexpr (std::is_same_v<Event, Json>) {
        auto value = event;
        order_wire_records(value);
        return value;
    } else if constexpr (requires { event.anchor_id; }) {
        return {{"type", tag(Event::kType)},
                {"anchorId", event.anchor_id},
                {"timestampUs", event.timestamp_us}};
    } else {
        return {{"type", tag(Event::kType)},
                {"frameId", event.frame_id},
                {"timestampUs", event.timestamp_us}};
    }
}

} // namespace

std::optional<detail::EventFields> detail::fields(const TraceEvent& event) {
    return std::visit(
        [](const auto& item) -> std::optional<EventFields> {
            using Event = std::remove_cvref_t<decltype(item)>;
            if constexpr (std::is_same_v<Event, Json>) {
                auto type = read_tag(item);
                if (!type) return std::nullopt;
                return EventFields{*type, number(item, "frameId"), anchor(item),
                                   number(item, "timestampUs")};
            } else if constexpr (requires { item.anchor_id; }) {
                return EventFields{Event::kType, 0, item.anchor_id, item.timestamp_us};
            } else {
                return EventFields{Event::kType, item.frame_id, {}, item.timestamp_us};
            }
        },
        event);
}

std::string_view to_string(TraceError error) noexcept {
    switch (error) {
        case TraceError::RuntimeFile: return "trace runtime file";
        case TraceError::Encode: return "trace encode";
        case TraceError::Decode: return "trace decode";
        case TraceError::Digest: return "trace digest";
    }
    return "trace error";
}

Expected<std::vector<std::byte>, TraceError> encode_event(const TraceEvent& event) noexcept {
    try {
        const auto text =
            detail::wire_bytes(std::visit([](const auto& item) { return pack(item); }, event));
        const auto bytes = std::as_bytes(std::span{text});
        return std::vector<std::byte>(bytes.begin(), bytes.end());
    } catch (...) {
        return Unexpected{TraceError::Encode};
    }
}

Expected<TraceEvent, TraceError> decode_event(std::span<const std::byte> bytes) noexcept {
    try {
        constexpr lapilli::json::JsonLimits kLimits{.max_depth = 1024};
        if (bytes.size() > kLimits.max_bytes) return Unexpected{TraceError::Decode};
        std::string text;
        text.reserve(bytes.size());
        for (const auto byte : bytes) text.push_back(std::bit_cast<char>(byte));
        // Lapilli accepts one initial BOM. A literal NUL is not a JSON terminator.
        if (text.contains('\0')) return Unexpected{TraceError::Decode};
        auto value = detail::read_wire(lapilli::text::sanitize_utf8(text), kLimits);
        if (!value) return Unexpected{TraceError::Decode};
        order_wire_records(*value);
        return unpack(std::move(*value));
    } catch (...) {
        return Unexpected{TraceError::Decode};
    }
}

} // namespace anatomia::dynamic
