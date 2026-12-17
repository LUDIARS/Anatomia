#pragma once
#include "source.hpp"

namespace anatomia::dag {
// One TypeScript source. Only named top-level function declarations and
// their optional export wrappers. Never return a partial translation unit.
[[nodiscard]] std::expected<TranslationUnit, SourceError>
typescript_unit(std::string_view source, std::string_view location);
}
