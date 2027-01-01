// @spec feature: context 供給（ContextBundle / landing / impact）
#include "cli/common_args.hpp"
#include "common/json_records.hpp"
#include "core/bundle.hpp"

namespace anatomia::cli {
Result cmd_context(Arguments args) {
    const auto parsed = parse_common("context", args);
    if (!parsed) return Unexpected{parsed.error()};
    return observed("context", {}, parsed->repo, parsed->project, [&] {
        return with_context(*parsed, [&](const core::AnalysisContext& ctx) -> Result {
            core::BundleRequest request;
            request.task = parsed->task.value_or("analyze");
            const auto bundle = core::build_context_bundle(ctx, request);
            if (!bundle) return Unexpected{Error{bundle.error().message}};
            return json_output(records::encode(*bundle));
        });
    });
}
} // namespace anatomia::cli
