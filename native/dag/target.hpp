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
struct HunkLine {
    std::size_t row; // one-based base file line
    std::string text;
    bool changed;
};
struct CheckedHunks {
    std::size_t index;
    std::vector<HunkLine> postimage; // context and additions only, excluding gaps
};
[[nodiscard]] std::expected<CheckedHunks,TargetError>
resolve_hunks(std::span<const ScopedSource> scope, std::string_view patch);

[[nodiscard]] std::expected<Replacement,TargetError>
resolve_replacement(std::span<const ScopedSource> scope, std::string_view patch);
}
