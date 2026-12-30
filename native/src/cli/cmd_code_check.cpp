// @spec C++ code-level static checks
#include "code_checks/code_check_cli.hpp"
#include "registry.hpp"

#include <utility>

namespace anatomia::cli {
Result cmd_code_check(Arguments args) {
    auto result = code_checks::run_code_check_cli(args);
    if (!result) return Unexpected(Error{.message = result.error().message});
    if (result->exit_code == 2)
        return Unexpected(Error{.message = std::move(result->output), .exit_code = 2});
    return Output{.output = std::move(result->output), .exit_code = result->exit_code};
}
} // namespace anatomia::cli
