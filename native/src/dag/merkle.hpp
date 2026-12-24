// Domain: static-anatomy
#pragma once

#include "common/types.hpp"
#include "dag/error.hpp"
#include "dag/hash.hpp"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::dag {
// A missing value represents an unassigned child. Present values are nonempty
// lowercase hex, including abbreviated IDs used in the Node regression suite.
using ChildHashes = std::span<const std::optional<std::string>>;

// Success yields all 64 SHA-256 hex digits. Input order and multiplicity survive.
[[nodiscard]] Expected<std::string, HashError> file_hash(ChildHashes anchors);
// Compute the root digest over sorted file hashes, including duplicates.
[[nodiscard]] Expected<std::string, HashError> repo_hash(ChildHashes files);

// Keep the ordered file snapshots alongside their order-independent fingerprint.
struct RepoNode {
    std::string hash;
    std::vector<FileNode> files;
};

// The owning nodes preserve input order. Only child hashes are sorted for the digest.
[[nodiscard]] Expected<FileNode, DagDiagnostic> build_file_node(
    std::string_view file_path, std::vector<FunctionNode> functions,
    std::vector<TypeDecl> types = std::vector<TypeDecl>{});
// Reject files without a hash before building the repository snapshot.
[[nodiscard]] Expected<RepoNode, DagDiagnostic> build_repo_node(std::vector<FileNode> files);

} // namespace anatomia::dag
