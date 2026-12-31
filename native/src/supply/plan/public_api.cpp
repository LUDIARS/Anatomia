#include "supply/plan/public_api.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>

namespace anatomia::supply {
namespace {
// Names that are accessors wherever they appear. This is a curated list: a rule about the shape
// of a name would drop real API such as "getSnapshot".
constexpr std::array<std::string_view, 28> kAccessorNames{
    "at",      "back",   "begin",   "capacity", "cbegin", "cend",  "count",
    "crbegin", "crend",  "data",    "empty",    "end",    "first", "front",
    "get",     "has",    "isempty", "iterator", "key",    "last",  "length",
    "next",    "rbegin", "rend",    "second",   "set",    "size",  "value"};

bool operator_name(std::string_view name) {
    constexpr std::string_view kPrefix = "operator";
    if (!lapilli::text::ascii_iequals(name.substr(0, kPrefix.size()), kPrefix)) return false;
    if (name.size() == kPrefix.size()) return true;
    const char next = name[kPrefix.size()];
    return next != '_' && (next < '0' || next > '9') && (next < 'A' || next > 'Z') &&
           (next < 'a' || next > 'z');
}
} // namespace

bool is_accessor_name(std::string_view name) {
    const auto trimmed = lapilli::text::js_trim(name);
    std::string_view bare = trimmed;
    if (bare.starts_with('~')) bare.remove_prefix(1);
    if (bare.empty() || operator_name(bare)) return true;
    const auto lower = lapilli::text::ascii_lower(bare);
    std::string_view folded = lower;
    if (folded.starts_with("get_") || folded.starts_with("set_")) folded.remove_prefix(4);
    return std::ranges::contains(kAccessorNames, folded);
}

// Without a visibility flag on a function, "public" stays a naming convention.
bool is_public_api_name(std::string_view name) {
    return !name.empty() && !name.starts_with('_') && !is_accessor_name(name);
}
} // namespace anatomia::supply
