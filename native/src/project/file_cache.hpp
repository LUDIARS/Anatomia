#pragma once

#include "common/expected.hpp"
#include "common/types.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace anatomia::core {
// Thread-safety: thread-compatible. Concurrent writers replace complete gzip entries atomically.
class FileAnalysisCache {
public:
    explicit FileAnalysisCache(std::string directory) : directory_(std::move(directory)) {}
    // A missing, corrupt or obsolete file is a cache miss.
    [[nodiscard]] std::optional<FileNode> get(std::string_view path, std::string_view hash) const;
    // A failure to persist this optional entry never invalidates the analysis.
    [[nodiscard]] Expected<bool, std::string> set(std::string_view path, std::string_view hash,
                                                  const FileNode& file) const;

private:
    std::string directory_;
};
} // namespace anatomia::core
