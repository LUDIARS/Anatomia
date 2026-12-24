// Domain: code-checks
#pragma once

#include "code_checks/config.hpp"
#include "code_checks/types.hpp"
#include "common/expected.hpp"

#include <span>
#include <string>
#include <string_view>

namespace anatomia::code_checks {

// The runner receives the original source bytes and display path from the caller.
struct SourceInput {
    std::string file;
    std::string text;
};

// Case-insensitive extension selection for C++ sources and headers, excluding plain C.
extern const std::string_view cpp_extensions;

// Record ERROR and missing tokens on the live parse tree before checking the recovered AST.
[[nodiscard]] Expected<CodeCheckReport, CodeCheckDiagnostic> run_code_checks(
    std::span<const SourceInput> inputs, const CodeCheckConfig& config = default_config) noexcept;

} // namespace anatomia::code_checks
