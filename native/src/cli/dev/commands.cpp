#include "cli/dev/dev.hpp"

#include <array>

namespace anatomia::cli::dev {
namespace {
constexpr std::array kCommands{
    CommandView{"measure", cmd_measure},
    CommandView{"retune", cmd_retune},
    CommandView{"self-analyze", cmd_self_analyze},
};
} // namespace

std::span<const CommandView> commands() { return kCommands; }

} // namespace anatomia::cli::dev
