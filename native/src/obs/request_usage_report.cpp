#include "obs/request_usage_report.hpp"

#include "common/environment.hpp"
#include "obs/request_usage.hpp"
#include "obs/utc.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/lines.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <utility>

namespace anatomia::obs {
namespace {
constexpr std::size_t kMaxGroups = 1000;
constexpr std::size_t kMaxLines = 100000;

bool valid_event(const lapilli::Json& event) {
    if (!event.contains("transport") || !event.contains("operation") ||
        !event.at("operation").is_string() || !event.contains("caller") ||
        !event.at("caller").is_string() || !event.contains("status") ||
        !event.contains("duration_ms"))
        return false;
    const auto& transport = event.at("transport");
    const auto status = lapilli::json::js_number_value(event.at("status"));
    const auto duration = lapilli::json::js_number_value(event.at("duration_ms"));
    return (transport == "cli" || transport == "http" || transport == "mcp") &&
           std::isfinite(status) && std::trunc(status) == status && std::isfinite(duration) &&
           duration >= 0;
}
} // namespace

Expected<std::vector<std::string>, UsageError> usage_days(std::string_view from,
                                                          std::string_view to) noexcept {
    try {
        const auto first = detail::parse_day(from);
        const auto last = detail::parse_day(to);
        if (!first || !last) return Unexpected{UsageError::InvalidDate};
        if (*last < *first || *last - *first > std::chrono::days{30}) {
            return Unexpected{UsageError::InvalidRange};
        }
        std::vector<std::string> dates;
        for (auto day = *first; day <= *last; day += std::chrono::days{1}) {
            dates.push_back(detail::utc_day(day));
        }
        return dates;
    } catch (...) {
        return Unexpected{UsageError::ReadError};
    }
}

void UsageTotals::add(std::string_view line) noexcept {
    try {
        if (lapilli::text::js_trim(line).empty()) return;
        const auto entry = lapilli::json::try_parse(line);
        // JSON.parse rejects a leading BOM even though String.trim accepts it.
        if (!entry || line.starts_with("\xEF\xBB\xBF")) {
            ++malformed_lines_;
            return;
        }
        const auto message = entry->find("msg");
        if (message == entry->end()) return;
        const auto* name = message->get_ptr<const std::string*>();
        if (name == nullptr || std::string_view{*name} != kRequestEvent) return;
        if (!entry->contains("ctx") || !valid_event(entry->at("ctx"))) {
            ++malformed_lines_;
            return;
        }
        const auto& event = entry->at("ctx");
        const auto key = lapilli::json::stringify(
            lapilli::Json::array({event.at("transport"), event.at("operation"), event.at("caller"),
                                  event.at("status")}));
        if (!groups_.has(key)) {
            if (groups_.size() >= kMaxGroups) {
                truncate();
                return;
            }
            groups_.set(key, Group{event.at("transport").get<std::string>(),
                                   event.at("operation").get<std::string>(),
                                   event.at("caller").get<std::string>(),
                                   lapilli::json::js_number_value(event.at("status"))});
        }
        auto& group = *groups_.get(key);
        ++total_;
        ++group.count;
        if (group.status >= 400) ++group.errors;
        group.duration_ms += lapilli::json::js_number_value(event.at("duration_ms"));
    } catch (...) {
        ++malformed_lines_;
    }
}

lapilli::Json UsageTotals::snapshot() const {
    auto sorted = lapilli::Json::array();
    for (const auto& [key, group] : groups_) {
        sorted.push_back({{"transport", group.transport},
                          {"operation", group.operation},
                          {"caller", group.caller},
                          {"status", group.status},
                          {"count", group.count},
                          {"errors", group.errors},
                          {"duration_ms", group.duration_ms}});
    }
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& a, const auto& b) { return a.at("count") > b.at("count"); });
    return {{"total", total_},
            {"malformedLines", malformed_lines_},
            {"truncated", truncated_},
            {"groups", std::move(sorted)}};
}

// Validate every day before joining its path. Missing logs represent gaps in
// retention, while unreadable logs fail the report. The line budget resets
// per file and the distinct-group budget spans the whole request.
Expected<lapilli::Json, UsageError> read_usage_report(
    std::span<const std::string> days,
    const std::optional<std::filesystem::path>& logs_dir) noexcept {
    try {
        auto root =
            logs_dir
                ? *logs_dir
                : lapilli::fs::from_utf8(
                      anatomia::read_environment_variable("VESTIGIUM_LOGS_DIR").value_or("logs"));
        if (root.empty()) root = ".";
        root = std::filesystem::absolute(root).lexically_normal() / "anatomia";
        UsageTotals totals;
        std::vector<std::string> available;
        for (const auto& day : days) {
            if (!detail::parse_day(day)) return Unexpected{UsageError::InvalidDate};
            const auto file = root / (day + ".jsonl");
            std::error_code error;
            const auto status = std::filesystem::status(file, error);
            if (error == std::errc::no_such_file_or_directory) continue;
            if (error || !std::filesystem::is_regular_file(status))
                return Unexpected{UsageError::ReadError};
            std::ifstream input(file, std::ios::binary);
            if (!input) return Unexpected{UsageError::ReadError};
            lapilli::lines::LineReader lines(input,
                                             {.overflow = lapilli::lines::Overflow::truncate_emit});
            std::size_t count = 0;
            while (const auto line = lines.next()) {
                if (++count > kMaxLines) {
                    totals.truncate();
                    break;
                }
                if (line->truncated)
                    totals.truncate();
                else
                    totals.add(line->text);
            }
            if (input.bad()) return Unexpected{UsageError::ReadError};
            available.push_back(day);
        }
        auto report = totals.snapshot();
        report["requestedDays"] = days;
        report["availableDays"] = std::move(available);
        report["coverage"] = "retained completed-call events only";
        return report;
    } catch (...) {
        return Unexpected{UsageError::ReadError};
    }
}
} // namespace anatomia::obs
