#pragma once
#include "source.hpp"

namespace anatomia::dag {
// A complete, trusted analysis scope. Paths are repo-relative. No filesystem
// lookup or unscoped fallback is permitted when matching a submitted patch.
struct ScopedSource { std::string path, bytes; };
// Match a complete staged SHA-1 ID provided by the isolated launcher.
[[nodiscard]] bool staged_blob(std::string_view bytes,std::string_view id);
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
struct LineDelta {
    std::size_t start;
    bool mixed=false;
    std::string before, after; // contiguous hunk images, not the omitted gaps
};
enum class DiffFormat { compact, git_index };
struct CheckedHunks {
    std::size_t index;
    std::string after_file;
    std::vector<LineDelta> deltas;
    std::vector<HunkLine> postimage; // context and additions only, excluding gaps
};
[[nodiscard]] std::expected<CheckedHunks,TargetError>
resolve_hunks(std::span<const ScopedSource> scope, std::string_view patch,
               DiffFormat format=DiffFormat::compact);

// All sections must name distinct, unambiguous entries in the same scope.
[[nodiscard]] std::expected<std::vector<CheckedHunks>,TargetError>
resolve_change(std::span<const ScopedSource> scope, std::string_view patch,
               DiffFormat format=DiffFormat::compact);

[[nodiscard]] std::expected<Replacement,TargetError>
resolve_replacement(std::span<const ScopedSource> scope, std::string_view patch);
}
