// Domain: static-anatomy
#include "merkle.hpp"

#include <algorithm>
#include <utility>
#include <vector>

namespace anatomia::dag {
namespace {
Expected<std::string, HashError> aggregate(ChildHashes children, HashError missing) {
    std::vector<std::string_view> sorted;
    sorted.reserve(children.size());
    for (const auto& child : children) {
        if (!child) return Unexpected(missing);
        if (child->empty() || child->find_first_not_of("0123456789abcdef") != std::string::npos) {
            return Unexpected(HashError::invalid_hex);
        }
        sorted.emplace_back(*child);
    }
    // ASCII hex has the same ordering as Node's default UTF-16 sort.
    std::ranges::sort(sorted);
    std::string input;
    for (const auto child : sorted) {
        if (!input.empty()) input += '\n';
        input += child;
    }
    return sha256_hex(input);
}
} // namespace

Expected<std::string, HashError> file_hash(ChildHashes anchors) {
    return aggregate(anchors, HashError::missing_anchor);
}

Expected<std::string, HashError> repo_hash(ChildHashes files) {
    return aggregate(files, HashError::missing_file_hash);
}

namespace {
DagDiagnostic aggregate_error(HashError code) {
    if (code == HashError::invalid_hex) return {DagError::InvalidHex, "invalid hexadecimal hash"};
    return {DagError::DigestFailed, "SHA-256 failed"};
}
} // namespace

Expected<FileNode, DagDiagnostic> build_file_node(std::string_view file_path,
                                                  std::vector<FunctionNode> functions,
                                                  std::vector<TypeDecl> types) {
    std::vector<std::optional<std::string>> ids;
    ids.reserve(functions.size());
    for (const auto& fn : functions) {
        if (!fn.id) {
            return Unexpected{DagDiagnostic{DagError::MissingAnchor,
                                            "buildFileNode: function \"" + fn.name +
                                                "\" has no AnchorId (run hash step first)"}};
        }
        ids.emplace_back(fn.id->value);
    }
    auto digest = file_hash(ids);
    if (!digest) return Unexpected{aggregate_error(digest.error())};
    FileNode file;
    file.path = file_path;
    file.hash = std::move(*digest);
    file.functions = std::move(functions);
    if (!types.empty()) file.types = std::move(types);
    return file;
}

Expected<RepoNode, DagDiagnostic> build_repo_node(std::vector<FileNode> files) {
    std::vector<std::optional<std::string>> hashes;
    hashes.reserve(files.size());
    for (const auto& file : files) {
        if (!file.hash) {
            return Unexpected{DagDiagnostic{
                DagError::MissingFileHash,
                "buildRepoNode: file \"" + file.path + "\" has no hash (run buildFileNode first)"}};
        }
        hashes.push_back(file.hash);
    }
    auto digest = repo_hash(hashes);
    if (!digest) return Unexpected{aggregate_error(digest.error())};
    return RepoNode{.hash = std::move(*digest), .files = std::move(files)};
}
} // namespace anatomia::dag
