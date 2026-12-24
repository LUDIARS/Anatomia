// Domain: delivery-surface
#include "registry.hpp"

namespace anatomia::cli {

Result cmd_entrypoints(Arguments) {
    return Unexpected(Error{.message = "native ではまだ", .exit_code = 2});
}

} // namespace anatomia::cli
