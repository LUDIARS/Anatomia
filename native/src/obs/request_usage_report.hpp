#pragma once

#include "common/expected.hpp"

#include <lapilli/json.hpp>
#include <lapilli/ordered.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::obs {

enum class UsageError : std::uint8_t { InvalidDate, InvalidRange, ReadError };

// Return the caller-facing explanation for a date-range or log-read failure.
[[nodiscard]] constexpr std::string_view to_string(UsageError error) noexcept {
    switch (error) {
        case UsageError::InvalidDate: return "Expected UTC dates YYYY-MM-DD";
        case UsageError::InvalidRange: return "Expected an inclusive range of 1 to 31 days";
        case UsageError::ReadError: return "Failed to read retained usage events";
    }
    return "Unknown usage error";
}

// Validate and enumerate one to 31 consecutive UTC days, including both endpoints.
[[nodiscard]] Expected<std::vector<std::string>, UsageError> usage_days(
    std::string_view from, std::string_view to) noexcept;

// Bounded aggregation of retained call completions across transports and services.
class UsageTotals {
public:
    // Inspect a JSONL record and retain only fields that contribute to the report.
    void add(std::string_view line) noexcept;
    // Flag incomplete coverage when the reader encounters an input limit.
    void truncate() noexcept { truncated_ = true; }
    // List the busiest groups first, keeping the original order for tied counts.
    [[nodiscard]] lapilli::Json snapshot() const;

private:
    struct Group {
        std::string transport;
        std::string operation;
        std::string caller;
        double status = 0;
        std::size_t count = 0;
        std::size_t errors = 0;
        double duration_ms = 0;
    };

    std::size_t total_ = 0;
    std::size_t malformed_lines_ = 0;
    bool truncated_ = false;
    lapilli::OrderedMap<std::string, Group> groups_;
};

// Stream daily logs and report requested and available days separately.
[[nodiscard]] Expected<lapilli::Json, UsageError> read_usage_report(
    std::span<const std::string> days,
    const std::optional<std::filesystem::path>& logs_dir = std::nullopt) noexcept;

} // namespace anatomia::obs
