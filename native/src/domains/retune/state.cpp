#include "domains/retune/state.hpp"

#include <lapilli/js_math.hpp>

#include <cstdlib>

namespace anatomia::domains::retune {

double halt_after_iterations() {
    const auto* raw = std::getenv("RETUNE_HALT_AFTER");
    return raw ? lapilli::js_math::js_to_number(raw) : 2;
}

RetuneState record_pass(const RetuneState& state, const Taxonomy& taxonomy,
                        std::optional<std::string_view> at) {
    auto next = state;
    ++next.iterations;
    if (at) next.last_run_at = *at;
    std::size_t modules = 0;
    for (const auto& domain : taxonomy.domains) modules += domain.modules.size();
    next.history.push_back({next.iterations, taxonomy.domains.size(), modules,
                            taxonomy.unassigned ? taxonomy.unassigned->count : 0});
    return next;
}

bool should_halt_for_human(const RetuneState& state) {
    return static_cast<double>(state.iterations) >= halt_after_iterations();
}

} // namespace anatomia::domains::retune
