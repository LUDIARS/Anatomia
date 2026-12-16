#pragma once

#include "hash.hpp"
#include <optional>
#include <span>

namespace anatomia::dag {
// A missing value represents an unassigned child. Present values are nonempty
// lowercase hex, including abbreviated IDs used in the Node regression suite.
using ChildHashes = std::span<const std::optional<std::string>>;

// Success yields all 64 SHA-256 hex digits. Input order and multiplicity survive.
[[nodiscard]] std::expected<std::string, HashError> file_hash(ChildHashes anchors);
[[nodiscard]] std::expected<std::string, HashError> repo_hash(ChildHashes files);
}
