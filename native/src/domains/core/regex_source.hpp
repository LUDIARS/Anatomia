// Domain: domain-modeling
#pragma once

#include "common/types.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::domains {

// Key and offending source remain available to the calling rule's diagnostic.
struct InvalidRegexParam {
    std::string key;
    std::string pattern;
    std::string problem;
};

// Return the Node diagnostic, including the inline flag hint, or no problem.
[[nodiscard]] std::optional<std::string> regex_source_problem(std::string_view source);

// Check JS RegExp syntax using the shared regex layer.
[[nodiscard]] bool is_valid_regex_source(std::string_view source);

// Only string-valued *Pattern entries participate. A null pointer means missing parameters.
// Both parameter pointers below are borrowed for the duration of the call.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> regex_param_entries(
    const Json* params);

// Report every malformed pattern in JS key order.
[[nodiscard]] std::vector<InvalidRegexParam> invalid_regex_params(const Json* params);

} // namespace anatomia::domains
