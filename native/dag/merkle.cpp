#include "merkle.hpp"

#include <algorithm>
#include <vector>

namespace anatomia::dag {
namespace {
std::expected<std::string, HashError> aggregate(ChildHashes children, HashError missing) {
    std::vector<std::string_view> sorted;
    sorted.reserve(children.size());
    for (const auto& child : children) {
        if (!child) return std::unexpected(missing);
        if (child->empty() || child->find_first_not_of("0123456789abcdef") != std::string::npos) {
            return std::unexpected(HashError::invalid_hex);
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
}

std::expected<std::string, HashError> file_hash(ChildHashes anchors) {
    return aggregate(anchors, HashError::missing_anchor);
}

std::expected<std::string, HashError> repo_hash(ChildHashes files) {
    return aggregate(files, HashError::missing_file_hash);
}
}
