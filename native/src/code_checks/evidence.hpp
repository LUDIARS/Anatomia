// @spec C++ code-level static checks
#pragma once
#include "code_checks/query.hpp"
#include "code_checks/types.hpp"

#include <utility>

namespace anatomia::code_checks::query {
// Construct the common evidence in the order used by the Node report.
inline RawFinding make_finding(CheckCategory category, std::string rule, const AstNode& node,
                               std::string message,
                               std::optional<std::string> symbol = std::nullopt) {
    const auto point = position(node);
    RawFinding raw;
    raw.category = category;
    raw.rule = std::move(rule);
    raw.line = point.line;
    raw.column = point.column;
    raw.message = std::move(message);
    raw.symbol = std::move(symbol);
    return raw;
}
// Retain numeric fields even when the configured threshold is zero.
inline RawFinding with_measurement(RawFinding raw, std::size_t value, double threshold) {
    raw.value = static_cast<double>(value);
    raw.threshold = threshold;
    return raw;
}
// File-level statements have no symbol property.
inline std::optional<std::string> symbol_at(const AstNode& node) {
    if (const auto* fn = enclosing_function(node)) {
        return function_name(*fn);
    }
    return std::nullopt;
}
// Parameter and complexity checks point to the declared name.
inline const AstNode& function_anchor(const AstNode& function [[clang::lifetimebound]]) {
    const auto* declarator = function_declarator(function);
    return declarator ? *declarator : function;
}
} // namespace anatomia::code_checks::query
