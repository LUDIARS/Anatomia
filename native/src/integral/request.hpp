#pragma once

#include "common/expected.hpp"
#include "integral/types.hpp"

namespace anatomia::integral {

// "function", "domain" or "scene". Anything else is nullopt.
[[nodiscard]] std::optional<IntegralScope> scope_from(std::string_view name);
// Read the untyped `graph` hint of a request with the coercions of integralSearch(). A value that
// JavaScript cannot iterate, which Node answers with a TypeError, is IntegralError::Decode.
[[nodiscard]] Expected<IntegralGraphHint, IntegralError> read_hint(const Json& value);
// Read the untyped `range` of a request. Limits convert like a relational comparison does and an
// unknown climb level stays below the module layer.
[[nodiscard]] IntegralRange read_range(const Json& value);

} // namespace anatomia::integral
