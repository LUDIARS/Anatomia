#pragma once

#include "common/expected.hpp"

#include <lapilli/json.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::cache {
// Enumerate array indices before the remaining keys at each object level.
[[nodiscard]] lapilli::Json ordered_json(const lapilli::Json& input);

enum class CacheError : std::uint8_t { Invalid, TooLarge, TooDeep, NotUtf8, ReadError, Internal };

// Describe the failure without disclosing input data or a private file name.
[[nodiscard]] constexpr std::string_view to_string(CacheError error) noexcept {
    switch (error) {
        case CacheError::Invalid: return "Invalid cache JSON";
        case CacheError::TooLarge: return "Cache JSON exceeds byte or element limit";
        case CacheError::TooDeep: return "Cache JSON exceeds nesting limit";
        case CacheError::NotUtf8: return "Cache value contains a lone UTF-16 code unit";
        case CacheError::ReadError: return "Cannot read cache transcript";
        case CacheError::Internal: return "Cannot process cache data";
    }
    return "Unknown cache error";
}

// Owning cache value. UTF-16 accessors also represent a JS slice ending inside a pair.
// Only stringify() is a persistence format. Tagged names are private to cache values and transcript
// aggregation.
class CacheValue {
public:
    // Parse wire JSON with the same byte, value and nesting limits as the regular API.
    [[nodiscard]] static Expected<CacheValue, CacheError> parse(
        std::string_view text, const lapilli::json::JsonLimits& limits) noexcept;
    // Import ordinary JSON without serializing integers through a double.
    [[nodiscard]] static Expected<CacheValue, CacheError> from_json(
        const lapilli::Json& input) noexcept;
    // Report a surviving lone UTF-16 unit instead of silently replacing it.
    [[nodiscard]] Expected<lapilli::Json, CacheError> as_json() const noexcept;
    // Return standard JSON.stringify bytes, including escaped lone UTF-16 units.
    [[nodiscard]] std::string stringify(int indent = 0) const;
    // String scalars and property names are returned by value, never as borrowed views.
    [[nodiscard]] std::optional<std::u16string> text() const;
    // Enumerate owned property names in JS order, or none for a non-object.
    [[nodiscard]] std::vector<std::u16string> keys() const;
    // Return an owned subtree. Absence is distinct from a present JSON null.
    [[nodiscard]] std::optional<CacheValue> member(std::u16string_view name) const;
    // Return the indexed array item, or no value for a non-array or missing index.
    [[nodiscard]] std::optional<CacheValue> element(std::size_t index) const;

private:
    friend struct CacheStatsReport;
    CacheValue(lapilli::Json value, bool tagged);
    // Canonicalize names from tagged and ordinary rows before grouping them together.
    [[nodiscard]] std::string group_key(const std::string& field) const;
    [[nodiscard]] static std::u16string group_text(std::string_view key);
    lapilli::Json value_;
    bool tagged_;
};
} // namespace anatomia::cache
