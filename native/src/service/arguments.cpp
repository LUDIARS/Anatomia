// Domain: delivery-surface
// @spec 型 / 要求を拒否する code
#include "service/arguments.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace anatomia::service {
namespace {
constexpr std::size_t kMostIdLength = 96;

std::size_t characters(std::string_view text) {
    return static_cast<std::size_t>(std::ranges::count_if(
        text, [](char ch) { return (static_cast<unsigned char>(ch) & 0xC0U) != 0x80U; }));
}

bool fits(const portus::Json& value, TextLimits limits) {
    if (!value.is_string()) return false;
    const auto length = characters(value.as_string());
    return length >= limits.least && length <= limits.most;
}

bool is_id(std::string_view text) {
    const auto plain = [](char ch) {
        return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9');
    };
    return !text.empty() && text.size() <= kMostIdLength && plain(text.front()) &&
           std::ranges::all_of(text, [&plain](char ch) {
               return plain(ch) || ch == '.' || ch == '_' || ch == '-';
           });
}
} // namespace

const portus::Json* Arguments::take(const std::string& key) {
    known_.insert(key);
    return params_.find(key);
}

void Arguments::reject(const std::string& key, std::string_view expected) {
    if (problem_.empty()) problem_ = key + " must be " + std::string(expected);
}

std::string Arguments::project() {
    const auto* value = take("project");
    if (value != nullptr && value->is_string() && is_id(value->as_string()))
        return value->as_string();
    reject("project", "a project id");
    return {};
}

std::optional<std::string> Arguments::text(const std::string& key, TextLimits limits) {
    const auto* value = take(key);
    if (value == nullptr) return std::nullopt;
    if (fits(*value, limits)) return value->as_string();
    reject(key, "a text within its limits");
    return std::nullopt;
}

std::vector<std::string> Arguments::texts(const std::string& key, std::size_t most,
                                          TextLimits limits) {
    const auto* value = take(key);
    if (value == nullptr) return {};
    const auto& items = value->items();
    std::vector<std::string> out;
    std::set<std::string_view> seen;
    if (items.empty() || items.size() > most) {
        reject(key, "a list within its limits");
        return out;
    }
    for (const auto& item : items) {
        if (!fits(item, limits) || !seen.insert(item.as_string()).second) {
            reject(key, "a list of different texts within their limits");
            return {};
        }
        out.push_back(item.as_string());
    }
    return out;
}

std::int64_t Arguments::integer(const std::string& key, std::int64_t least, std::int64_t most,
                                std::int64_t fallback) {
    const auto* value = take(key);
    if (value == nullptr) return fallback;
    const auto number = value->as_number(std::nan(""));
    if (value->is_number() && number >= static_cast<double>(least) &&
        number <= static_cast<double>(most) && std::trunc(number) == number)
        return static_cast<std::int64_t>(number);
    reject(key, "an integer from " + std::to_string(least) + " to " + std::to_string(most));
    return fallback;
}

bool Arguments::flag(const std::string& key, bool fallback) {
    const auto* value = take(key);
    if (value == nullptr) return fallback;
    if (!value->is_bool()) reject(key, "true or false");
    return value->as_bool(fallback);
}

void Arguments::require(bool holds, std::string_view rule) {
    if (!holds && problem_.empty()) problem_ = rule;
}

std::string Arguments::problem() const {
    if (!problem_.empty()) return problem_;
    const auto& members = params_.members();
    const bool all_known = std::ranges::all_of(
        members, [this](const auto& member) { return known_.contains(member.first); });
    return all_known ? "" : "the request has a field that this operation does not take";
}

} // namespace anatomia::service
