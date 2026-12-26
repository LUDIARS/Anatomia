#pragma once

#include "knowledge/error.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::knowledge::detail {

// Build a diagnostic for errors without head-conflict details.
[[nodiscard]] Unexpected<KnowledgeFailure> knowledge_failure(KnowledgeError code,
                                                             std::string message);
// Compute the prefixed SHA-256 used by both persistent formats.
[[nodiscard]] std::string sha256_digest(std::string_view bytes);
// Read bytes without silently treating access failures as missing files.
[[nodiscard]] std::optional<std::string> read_optional(const std::filesystem::path& path);

// Both Node and native writers use an exclusively created file. Remove only a lock we acquired.
class FileLock {
public:
    // Try the same exclusive file creation as Node open with wx.
    explicit FileLock(std::filesystem::path path);
    ~FileLock() noexcept;
    FileLock(const FileLock&) = delete;
    FileLock& operator=(const FileLock&) = delete;
    // Report whether this writer owns the lock.
    [[nodiscard]] bool owns_lock() const noexcept { return acquired_; }

private:
    std::filesystem::path path_;
    bool acquired_ = false;
};

// Stage on the same filesystem as the generated files so that rename is atomic.
class StagingDirectory {
public:
    // Create an exclusive scratch directory next to the generated root.
    explicit StagingDirectory(const std::filesystem::path& root);
    ~StagingDirectory() noexcept;
    StagingDirectory(const StagingDirectory&) = delete;
    StagingDirectory& operator=(const StagingDirectory&) = delete;
    // The directory remains owned until the write or rollback finishes.
    [[nodiscard]] const std::filesystem::path& stage_path() const noexcept { return path_; }

private:
    std::filesystem::path path_;
};

} // namespace anatomia::knowledge::detail
