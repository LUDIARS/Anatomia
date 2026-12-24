// Domain: deterministic-cache
#pragma once

#include "providers/contracts/runtime.hpp"

#include <optional>
#include <string_view>

namespace anatomia::providers {

// Agreement between SDK model identifiers and Claude model resolution.
struct AnthropicModelContract {
    // Return a diagnostic if the resolved model violates the provider contract.
    [[nodiscard]] static ContractVerdict post(std::string_view result,
                                              std::optional<std::string_view> model = std::nullopt);
};

} // namespace anatomia::providers
