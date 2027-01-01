#include "runtime.hpp"

#include "obs/utc.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <system_error>

#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif

namespace anatomia::contracts {
namespace {
namespace fs = std::filesystem;
using namespace std::chrono;
using obs::detail::utc_day;

std::string iso_time(system_clock::time_point time) {
    const auto day = floor<days>(time);
    const hh_mm_ss clock(floor<milliseconds>(time) - day);
    const auto two = [](auto n) { return std::to_string(100 + n.count()).substr(1); };
    return utc_day(day) + "T" + two(clock.hours()) + ":" + two(clock.minutes()) + ":" +
           two(clock.seconds()) + "." +
           std::to_string(1000 + clock.subseconds().count()).substr(1) + "Z";
}

std::optional<std::string> archive_day(std::string_view filename) {
    if (filename.starts_with('.')) filename.remove_prefix(1);
    if (!filename.starts_with("contracts-")) return std::nullopt;
    filename.remove_prefix(10);
    if (!filename.ends_with(".jsonl") && !filename.ends_with(".part")) return std::nullopt;
    const auto stem = filename.substr(0, filename.rfind('.'));
    if (stem.size() > 10 && stem[10] != '.') return std::nullopt;
    const auto day = stem.substr(0, 10);
    if (!obs::detail::parse_day(day)) return std::nullopt;
    return std::string(day);
}

void prune_archive(const fs::path& archive, sys_days cutoff) {
    if (cutoff < sys_days{year{0} / 1 / 1}) return;
    const auto first_retained = utc_day(cutoff);
    for (const auto& entry : fs::directory_iterator(archive)) {
        const auto stamp = archive_day(lapilli::fs::to_utf8(entry.path().filename()));
        if (stamp && *stamp < first_retained && !entry.is_directory()) fs::remove(entry.path());
    }
}

void publish(const fs::path& active, const fs::path& archive, const std::string& day) {
    fs::create_directories(archive);
#ifdef _WIN32
    const auto pid = _getpid();
#else
    const auto pid = getpid();
#endif
    const auto now = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
    const auto claim = archive / (".contracts-" + day + "." + std::to_string(pid) + "." +
                                  std::to_string(now) + ".part");
    const auto target = archive / ("contracts-" + day + ".jsonl");
    std::error_code error;
    fs::rename(active, claim, error);
    if (error == std::errc::no_such_file_or_directory) return;
    if (error) throw fs::filesystem_error("claim contract log", active, error);
    fs::create_hard_link(claim, target, error);
    if (error == std::errc::file_exists) {
        const auto contents = lapilli::fs::read_file_or_throw(claim, lapilli::unlimited);
        lapilli::fs::append_file(target, contents);
    } else if (error) {
        throw fs::filesystem_error("archive contract log", target, error);
    }
    fs::remove(claim);
}
} // namespace

ContractLog::ContractLog(const lapilli::process::EnvList& env) {
    const auto dir = lapilli::process::env_get(env, "VESTIGIUM_LOGS_DIR").value_or("");
    directory_ = dir.empty() ? fs::current_path() / "logs" : lapilli::fs::from_utf8(dir);
    const auto text = lapilli::text::js_trim(
        lapilli::process::env_get(env, "AUGUR_CONTRACT_LOG_RETENTION_DAYS").value_or(""));
    if (text.empty()) return;
    const auto n = lapilli::js_math::js_to_number(text);
    if (lapilli::js_math::js_is_integer(n) && n >= 0) {
        // A value beyond the four-digit archive date range retains all archives.
        retention_ = days{static_cast<int>(std::min(n, 4'000'000.0))};
    }
}

// Use JST mtime to archive the previous day on the first new write.
void ContractLog::rotate(sys_days today) {
    if (confirmed_ == today) return;
    const auto active = directory_ / "contracts.jsonl";
    std::error_code error;
    const auto modified = fs::last_write_time(active, error);
    if (!error) {
#ifdef _MSVC_STL_VERSION
        // MSVC's file_clock exposes its conversion through utc_clock.
        const auto system_time = clock_cast<system_clock>(modified);
#else
        const auto system_time = file_clock::to_sys(modified);
#endif
        const auto day = floor<days>(system_time + hours{9});
        if (day < today) {
            const auto archive = directory_ / "archive";
            publish(active, archive, utc_day(day));
            prune_archive(archive, today - retention_);
        }
    }
    confirmed_ = today;
}

void ContractLog::record(const ContractSpec& spec, system_clock::time_point observed_at,
                         std::string_view message, std::string_view phase,
                         std::string_view reason) noexcept {
    try {
        const obs::LockGuard lock(mutex_);
        fs::create_directories(directory_);
        const auto now = system_clock::now();
        try {
            rotate(floor<days>(now + hours{9}));
        } catch (...) {
            // Keep recording, and retry housekeeping on the next event.
            confirmed_.reset();
        }
        lapilli::Json context = {{"contract", spec.contract_id},
                                 {"id", spec.id},
                                 {"where", spec.where},
                                 {"observed_at", iso_time(observed_at)},
                                 {"phase", phase}};
        if (!reason.empty()) context["reason"] = reason;
        const lapilli::Json line = {{"time", iso_time(now)}, {"msg", message}, {"ctx", context}};
        lapilli::fs::append_file(directory_ / "contracts.jsonl",
                                 lapilli::json::stringify(line) + "\n");
    } catch (...) {
        // Observation failures do not affect the operation being observed.
        return;
    }
}
} // namespace anatomia::contracts
