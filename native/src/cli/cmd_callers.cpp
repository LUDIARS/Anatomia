// @spec caller / callee
#include "project/query_adapters.hpp"

namespace anatomia::cli {
Result cmd_callers(Arguments args) {
    return detail::run_symbol(args, detail::Lookup::Callers, "callers");
}
} // namespace anatomia::cli
