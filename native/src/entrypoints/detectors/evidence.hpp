#pragma once

#include "entrypoints/detectors/scan.hpp"
#include "frameworks/scan_text.hpp"

namespace anatomia::entrypoints {
namespace scan = frameworks::scan;
namespace detail {
// Only emit unambiguous symbols that pass the repository's test policy.
inline void append(std::vector<EntryPointSeed>& seeds, const DetectorInput& input,
                   const std::string& path, const std::string& handler, EntryClass kind,
                   EntryDetectorName detector, const std::string& reason) {
    if (handler.empty()) return;
    auto seed = seed_for_name(input, path, handler, kind, detector, reason);
    if (seed) seeds.push_back(std::move(*seed));
}
// A timeout or invalid expression must not masquerade as an empty match.
[[nodiscard]] inline DetectorResult finish(const scan::Matcher& matcher,
                                           std::vector<EntryPointSeed> seeds) {
    if (matcher.error)
        return Unexpected{EntryPointFailure{EntryPointError::Pattern, matcher.error->message}};
    return seeds;
}
} // namespace detail
} // namespace anatomia::entrypoints
