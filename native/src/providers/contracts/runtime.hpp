// Domain: deterministic-cache
#pragma once

#include "providers/error.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::providers {

// Provider-facing signature of the shared observation wrapper. The observation
// must preserve both the value and any error returned by the resolver.
using ModelResolver = std::function<ProviderResult<std::string>(std::optional<std::string_view>)>;
using ContractVerdict = std::optional<std::string>; // reason on violation

// Model checks and identifiers for attributing observations to their source.
struct ContractSpec {
    std::function<ContractVerdict(std::optional<std::string_view>)> pre;
    std::function<ContractVerdict(std::string_view, std::optional<std::string_view>)> post;
    std::string contract_id;
    std::string id;
    std::string where;
};

// Wrap model resolution with checks while preserving its outcome.
[[nodiscard]] ModelResolver contract(ModelResolver resolver, ContractSpec spec);

} // namespace anatomia::providers
