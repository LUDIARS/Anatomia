#pragma once
#include "common/js/text.hpp"
#include "domains/program/types.hpp"

#include <stdexcept>

namespace anatomia::domains::program {
// Use the Node reference locale, surfacing collation failures to the enclosing result.
inline int compare(std::string_view a, std::string_view b) {
    const auto order = js::locale_compare(a, b);
    if (!order) throw std::runtime_error(std::string{js::to_string(order.error())});
    return *order;
}
// Use the same locale ordering for both modules and layer rules.
inline bool before(std::string_view a, std::string_view b) { return compare(a, b) < 0; }
// Normalize the one leading relative-path marker used by the layer matcher.
[[nodiscard]] std::string normalized(std::string_view path);
// Keep declaration and I/O diagnostics distinct for callers.
inline Unexpected<ProgramDomainFailure> failure(
    std::string message, ProgramDomainError code = ProgramDomainError::InvalidDeclaration) {
    return Unexpected{ProgramDomainFailure{code, std::move(message)}};
}
} // namespace anatomia::domains::program
