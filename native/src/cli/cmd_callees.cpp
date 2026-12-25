// @spec caller / callee
#include "project/query_adapters.hpp"

namespace anatomia::cli {
Result cmd_callees(Arguments args) {
    return detail::run_symbol(args, detail::Lookup::Callees, "callees");
}
} // namespace anatomia::cli
