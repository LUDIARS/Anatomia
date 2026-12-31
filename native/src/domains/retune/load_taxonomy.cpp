#include "domains/retune/load_taxonomy.hpp"

#include "domains/retune/artifacts.hpp"
#include "domains/retune/grouping.hpp"

#include <exception>
#include <utility>

namespace anatomia::domains::retune {

std::optional<ModuleResolver> load_taxonomy_resolver(std::string_view repo_path) noexcept {
    try {
        auto result = detail::read_taxonomy(repo_path, std::nullopt);
        if (!result || !*result || (**result).domains.empty()) return std::nullopt;
        auto resolver = module_resolver(std::move(**result));
        if (!resolver) return std::nullopt;
        return std::move(*resolver);
    } catch (const std::exception&) {
        // The read-only view uses directory grouping on any lookup failure.
        return std::nullopt;
    }
}

} // namespace anatomia::domains::retune
