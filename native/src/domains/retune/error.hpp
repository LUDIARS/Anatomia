// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::domains::retune {

enum class RetuneError : std::uint8_t {
    InvalidTaxonomy,
    Analysis,
    Provider,
    InvalidJson,
    FileSystem
};

// Keep the originating file or completion diagnostic available to the CLI.
struct RetuneDiagnostic {
    RetuneError code;
    std::string message;
};

// Return the stable category label independent of the input-specific message.
[[nodiscard]] std::string_view to_string(RetuneError code) noexcept;

} // namespace anatomia::domains::retune
