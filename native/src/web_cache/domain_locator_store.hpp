#pragma once

#include "web_cache/domain_locator.hpp"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>

namespace anatomia::web_cache {

enum class LocatorErrorCode : std::uint8_t { PrepareRequired, DomainNotFound };
// Return the wire spelling of the error code.
[[nodiscard]] std::string_view to_string(LocatorErrorCode code) noexcept;

// A query that the prepared generation cannot answer.
struct LocatorError {
    LocatorErrorCode code;
    std::string message;
};
template <class T>
using LocatorResult = Expected<T, LocatorError>;

// Which project and analysis the generation describes.
struct LocatorStamp {
    std::string project_id;
    std::string fingerprint;
    std::string prepared_at;
};

// Publish one complete immutable generation, then swap its small active pointer.
[[nodiscard]] CacheResult<std::monostate> write_domain_locator(
    std::string_view cache_dir, const LocatorStamp& stamp, std::span<const LocatedDomain> domains);

// The catalog as it stands on disk.
[[nodiscard]] LocatorResult<Json> list_prepared_domains(std::string_view cache_dir);

// Numbers outside the accepted range fall back to the defaults, as in the Node version.
struct FunctionQuery {
    std::string domain_id;
    std::optional<double> limit;
    std::optional<double> offset;
    std::optional<std::string> layer;
    std::optional<std::string> name;
};
// One page of a domain's functions, optionally filtered by a part of the name.
[[nodiscard]] LocatorResult<Json> list_prepared_functions(std::string_view cache_dir,
                                                          const FunctionQuery& query);

// The domains and positions of one anchor, bounded by one catalog and its shards.
[[nodiscard]] LocatorResult<Json> find_prepared_function(std::string_view cache_dir,
                                                         std::string_view anchor);

} // namespace anatomia::web_cache
