#pragma once
#include "source.hpp"

namespace anatomia::dag {
// A complete, trusted analysis scope. Paths are repo-relative. No filesystem
// lookup or unscoped fallback is permitted when matching a submitted patch.
struct ScopedSource { std::string path, bytes; };
struct Replacement {
    std::size_t index;
    std::string postimage;
};
enum class TargetError { unsupported, unknown, ambiguous, stale, unchanged };
[[nodiscard]] std::expected<Replacement,TargetError>
resolve_replacement(std::span<const ScopedSource> scope, std::string_view patch);
}
