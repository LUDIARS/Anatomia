#pragma once

#include "knowledge/error.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace anatomia::knowledge::detail {

// Build a diagnostic for errors without head-conflict details.
[[nodiscard]] Unexpected<KnowledgeFailure> failure(KnowledgeError code, std::string message);
// Compute the prefixed SHA-256 used by both persistent formats.
[[nodiscard]] std::string digest(std::string_view bytes);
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
    [[nodiscard]] bool acquired() const noexcept { return acquired_; }

private:
    std::filesystem::path path_;
    bool acquired_ = false;
};

} // namespace anatomia::knowledge::detail
