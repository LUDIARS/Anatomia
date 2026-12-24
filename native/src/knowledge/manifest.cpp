#include "manifest.hpp"

#include <lapilli/text.hpp>

#include <lorica/checked_integer.hpp>

namespace anatomia::knowledge::detail {
Json manifest_json(std::string_view bytes) {
    const auto text = lapilli::text::sanitize_utf8(bytes);
    return lapilli::json::parse(
        text, lapilli::json::JsonLimits{.max_bytes = text.size(), .max_elements = text.size()});
}
std::size_t manifest_index(const Json& value) {
    if (value.is_number_unsigned()) {
        const auto number = lorica::narrow<std::size_t>(value.get<Json::number_unsigned_t>());
        if (number) return *number;
    }
    throw std::out_of_range("manifest index must be a nonnegative integer");
}
std::optional<std::string> optional_text(const Json& value, std::string_view key) {
    if (!value.contains(key)) return {};
    return value.at(key).get_ref<const std::string&>();
}
} // namespace anatomia::knowledge::detail
