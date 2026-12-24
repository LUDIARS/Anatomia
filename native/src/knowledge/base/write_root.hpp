// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge {

// Only the project fields used to choose and validate the writable spec root.
struct KnowledgeWriteRootInput {
    std::string root_path;
    std::optional<std::string> knowledge_write_root;
    std::optional<std::vector<std::string>> spec_dirs;
};

enum class WriteRootError : std::uint8_t {
    OutsideProject,
    Ambiguous,
    Unavailable,
    Canonicalization,
};

// Describe why a repository-owned write root could not be chosen.
[[nodiscard]] std::string_view to_string(WriteRootError error) noexcept;

// Include the canonical path in diagnostics when the root resolves outside the repository.
struct WriteRootDiagnostic {
    WriteRootError code{};
    std::string message;
};

// Honor an explicit root, then the conventional root, then a unique in-project spec directory.
[[nodiscard]] Expected<std::string, WriteRootDiagnostic> resolve_knowledge_write_root(
    const KnowledgeWriteRootInput& project) noexcept;

} // namespace anatomia::knowledge
