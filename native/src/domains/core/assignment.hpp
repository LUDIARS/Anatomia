// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"
#include "domains/core/error.hpp"

#include <string_view>
#include <variant>

namespace anatomia::domains {

inline constexpr std::string_view kUnassignedDomain = "unassigned";

// A reserved relation state cannot become a semantic owner.
[[nodiscard]] bool is_reserved_domain_name(std::string_view name);

// Validate before loading a definition or compiling its rules.
[[nodiscard]] Expected<std::monostate, DomainDiagnostic> assert_domain_definition_name(
    std::string_view name) noexcept;

} // namespace anatomia::domains
