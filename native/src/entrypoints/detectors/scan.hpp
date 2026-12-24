// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "entrypoints/detectors/types.hpp"
#include "entrypoints/types.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::js {
class Regex;
struct RegexMatch;
} // namespace anatomia::js

namespace anatomia::entrypoints {

// List sources in localeCompare order after applying the test-file policy.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> convention_sources(
    const DetectorInput& input);
// Recognize JavaScript and TypeScript extensions including JSX and TSX.
[[nodiscard]] bool is_js_family(std::string_view path);
// Emit a seed only for an unambiguous, permitted handler symbol.
[[nodiscard]] std::optional<EntryPointSeed> seed_for_name(
    const DetectorInput& input, std::string_view path, std::string_view name,
    EntryClass entry_class, EntryDetectorName detector, std::string_view reason);
// Preserve UTF-16 capture values and restore lastIndex after matchAll iteration.
[[nodiscard]] Expected<std::vector<js::RegexMatch>, EntryPointFailure> captures(
    std::string_view text, js::Regex& pattern);

} // namespace anatomia::entrypoints
