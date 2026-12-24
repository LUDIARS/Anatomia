// Domain: domain-modeling
#pragma once

#include "common/types.hpp"

#include <lapilli/ordered.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::domains {

// Bind each metavariable once, preserving capture order for violation evidence.
struct MatchResult {
    lapilli::OrderedMap<std::string, std::string> bindings;
};

// Decode a placeholder identifier back to its dollar-prefixed name.
[[nodiscard]] std::optional<std::string> decode_metavar(std::string_view text);

// Recognize a complete encoded metavariable token.
[[nodiscard]] bool is_metavar(std::string_view text);

// Find the first pre-order match, retaining operator tokens and repeated bindings.
[[nodiscard]] std::optional<MatchResult> match_template_ast(const AstNode& pattern_root,
                                                            const AstNode& code_root);

} // namespace anatomia::domains
