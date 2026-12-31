// @spec 実 LLM / embedder（任意）
#include "providers/contracts/runtime.hpp"

#include "contracts/runtime.hpp"

#include <utility>

namespace anatomia::providers {
namespace {
// A rejected resolution is an exception for the shared wrapper, so that it records no verdict.
struct Rejected {
    ProviderFailure failure;
};
} // namespace

ModelResolver contract(ModelResolver resolver, ContractSpec spec) {
    return [resolver = std::move(resolver), spec = std::move(spec)](
               std::optional<std::string_view> model) -> ProviderResult<std::string> {
        contracts::ContractLog log;
        try {
            return contracts::contract(
                log, {.contract_id = spec.contract_id, .id = spec.id, .where = spec.where},
                [&]() -> std::string {
                    auto resolved = resolver(model);
                    if (!resolved) throw Rejected{resolved.error()};
                    return std::move(*resolved);
                },
                [&](const std::string& value) {
                    return spec.post ? spec.post(value, model) : std::nullopt;
                },
                [&]() { return spec.pre ? spec.pre(model) : std::nullopt; });
        } catch (Rejected& rejected) {
            return Unexpected{std::move(rejected.failure)};
        }
    };
}
} // namespace anatomia::providers
