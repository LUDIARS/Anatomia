// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>

namespace anatomia::knowledge {

enum class KnowledgeError : std::uint8_t {
    InvalidInput,
    InvalidLog,
    InvalidGraph,
    HeadConflict,
    StaleRevision,
    Conflict,
    Missing,
    Io,
    Digest,
    Analysis,
    Projection,
    External
};
// Return the stable diagnostic name for a knowledge operation failure.
[[nodiscard]] std::string_view to_string(KnowledgeError error) noexcept;

// Expose both heads so callers can refresh a stale proposal after a conflict.
struct KnowledgeHeadConflictError {
    static constexpr int kStatusCode = 409;
    std::optional<std::string> expected_head;
    std::optional<std::string> actual_head;
};

// Preserve the adapter-visible diagnostic, including paths and the original failing line.
struct KnowledgeFailure {
    KnowledgeError code;
    std::string message;
    std::optional<KnowledgeHeadConflictError> conflict;
};

template <class T>
using KnowledgeResult = Expected<T, KnowledgeFailure>;
using KnowledgeStatus = KnowledgeResult<std::monostate>;

} // namespace anatomia::knowledge
