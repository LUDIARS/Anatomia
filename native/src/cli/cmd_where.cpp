// @spec 着地点のみ（where）
#include "cli/common_args.hpp"
#include "supply/detectors.hpp"
#include "supply/json.hpp"

namespace anatomia::cli {
Result cmd_where(Arguments args) {
    const auto parsed = parse_common("where", args);
    if (!parsed) return Unexpected{parsed.error()};
    return observed("where", {}, parsed->repo, parsed->project, [&] {
        return with_context(*parsed, [&](const core::AnalysisContext& ctx) -> Result {
            const auto landings = supply::landings_for_task(
                ctx,
                {.description = parsed->task.value_or("analyze"), .domain_hints = std::nullopt});
            if (!landings) return Unexpected{Error{landings.error().message}};
            return json_output(supply::encode_landings(*landings));
        });
    });
}
} // namespace anatomia::cli
