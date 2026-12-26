// Domain: delivery-surface
// @spec 番号 / 要求を拒否する code
#pragma once

#include <celeritas/operation.hpp>

#include <cstdint>
#include <string>
#include <utility>

namespace anatomia::service {

inline constexpr std::uint16_t kContractVersion = 1;

// Provisional until the numbers enter AIFormat's register (spec/interface/common.md).
enum class OperationNumber : std::uint16_t {
    SceneGraphRead = 0x0a01,
    DomainMapRead = 0x0a07,
    CodeGraphSelect = 0x0a08,
    CodeSymbolSearch = 0x0a09,
};

enum class ServiceError : std::uint16_t {
    VersionUnsupported = 0x0a01,
    Unauthenticated = 0x0a02,
    InvalidArgument = 0x0a03,
    Forbidden = 0x0a04,
    Busy = 0x0a05,
    Unavailable = 0x0a06,
};

inline constexpr celeritas::ContractErrors kContractErrors{
    .version_unsupported = static_cast<std::uint16_t>(ServiceError::VersionUnsupported),
    .unauthenticated = static_cast<std::uint16_t>(ServiceError::Unauthenticated),
    .busy = static_cast<std::uint16_t>(ServiceError::Busy),
    .unavailable = static_cast<std::uint16_t>(ServiceError::Unavailable)};

[[nodiscard]] inline celeritas::Refusal refusal(ServiceError code, std::string message) {
    return {.code = static_cast<std::uint16_t>(code),
            .retryable = code == ServiceError::Busy || code == ServiceError::Unavailable,
            .message = std::move(message),
            .diagnostics = {}};
}

} // namespace anatomia::service
