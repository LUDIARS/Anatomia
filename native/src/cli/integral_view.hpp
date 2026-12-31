#pragma once

#include "cli/registry.hpp"
#include "integral/run.hpp"
#include "integral/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::cli {

// formatIntegral(report): the summary of `integral` and of `trace ingest --entry`.
[[nodiscard]] std::string integral_text(const integral::IntegralReport& report);
// Run the search for an entry whose scope is still the word that the user typed. Node accepts any
// word when it parses argv and fails with a TypeError in the search.
[[nodiscard]] Expected<integral::IntegralReport, Error> search_entry(
    const core::AnalysisContext& context, const std::string& ref,
    const std::optional<std::string>& scope, const Json& range,
    integral::RunIntegralOptions options);

} // namespace anatomia::cli
