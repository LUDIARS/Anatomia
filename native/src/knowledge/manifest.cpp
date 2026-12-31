#include "manifest.hpp"

#include <lapilli/text.hpp>

#include <lorica/byte_view.hpp>
#include <lorica/checked_integer.hpp>

#include <span>

namespace anatomia::knowledge::detail {
Json manifest_json(std::string_view bytes) {
    // Node 22 readFile limits bytes before UTF-8 replacement can expand the input.
    constexpr std::size_t kReadLimit = 0x7fffffff;
    const auto raw = std::as_bytes(std::span(bytes));
    const auto view = lorica::byte_view::make(raw.data(), raw.size(), kReadLimit);
    if (!view) throw std::length_error("Invalid string length");
    const auto text = lapilli::text::sanitize_utf8(bytes.substr(0, view->size()));
    lorica::input_budget budget{
        lapilli::json::JsonLimits{.max_bytes = text.size(), .max_elements = text.size()}.budget()};
    return lapilli::json::parse(text, budget);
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
