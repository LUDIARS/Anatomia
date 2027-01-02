#include "supply/plan/store.hpp"

#include "map/node_error.hpp"
#include "project/paths.hpp"
#include "supply/plan/detail.hpp"
#include "supply/plan/json.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <cerrno>
#include <filesystem>
#include <fstream>
#include <system_error>

namespace anatomia::supply {
namespace {
namespace fs = std::filesystem;

std::string quoted(std::string_view call, std::string_view path) {
    return std::string{call} + " '" + std::string{path} + "'";
}

std::string plan_dir(std::string_view repo_path) {
    return project::path::join(repo_path, kPlanDirRel);
}

// The reason why mkdir({ recursive: true }) and writeFile() fail, or nothing.
std::optional<std::string> write_plan(const std::string& dir, const std::string& file,
                                      std::string_view body) {
    std::error_code error;
    fs::create_directories(lapilli::fs::from_utf8(dir), error);
    if (error) return map::node_error(error.value(), quoted("mkdir", dir));
    const auto target = lapilli::fs::from_utf8(file);
    if (fs::is_directory(target, error)) return map::node_error(EISDIR, quoted("open", file));
    errno = 0;
    std::ofstream out(target, std::ios::binary | std::ios::trunc);
    if (!out) return map::node_error(errno, quoted("open", file));
    out << body;
    out.close();
    if (!out) return map::node_error(errno, "write");
    return std::nullopt;
}

// Error.message of the readFile() that failed for this path.
std::string read_failure(std::string_view file) {
    std::error_code error;
    const auto status = fs::status(lapilli::fs::from_utf8(file), error);
    if (fs::is_directory(status)) return map::node_error(EISDIR, "read");
#ifdef _WIN32
    // Like Node's readFile error, identify the absolute path used for the open.
    const auto resolved = project::path::resolve(file);
    if (resolved) file = *resolved;
#endif
    if (error == std::errc::not_a_directory) return map::node_error(ENOTDIR, quoted("open", file));
    return map::node_error(status.type() == fs::file_type::not_found ? ENOENT : EACCES,
                           quoted("open", file));
}
} // namespace

SupplyResult<std::string> plan_hash(std::string_view task, std::span<const std::string> repos) {
    return plan_detail::checked(SupplyError::Digest, [&] {
        std::vector<std::string> sorted{repos.begin(), repos.end()};
        std::ranges::sort(sorted, plan_detail::Utf16Less{});
        auto input = lapilli::text::js_trim(task);
        for (const auto& repo : sorted) input += '\0' + repo;
        constexpr std::size_t kHashLength = 16;
        return lapilli::crypto::sha256_hex(input).substr(0, kHashLength);
    });
}

SupplyResult<std::string> plan_file_path(std::string_view repo_path, std::string_view task_hash) {
    constexpr std::size_t kHashLength = 16;
    if (task_hash.size() != kHashLength ||
        task_hash.find_first_not_of("0123456789abcdef") != task_hash.npos)
        return Unexpected{
            SupplyFailure{SupplyError::Input, "invalid plan task hash: " + std::string{task_hash}}};
    return project::path::join(plan_dir(repo_path), std::string{task_hash} + ".json");
}

SupplyResult<SavePlanResult> save_plan(const Plan& plan,
                                       std::span<const PlanRepository> repositories) {
    return plan_detail::checked(SupplyError::Io, [&] {
        SavePlanResult out;
        for (const auto& [id, repo_path] : repositories) {
            auto file = plan_detail::require(plan_file_path(repo_path, plan.task_hash));
            if (!std::ranges::contains(plan.repos, id)) {
                out.failed.push_back(
                    {std::move(file), "repository id \"" + id + "\" is not present in the plan"});
                continue;
            }
            auto stored = plan;
            stored.stored_for_repo = id;
            auto reason = write_plan(plan_dir(repo_path), file,
                                     lapilli::json::stringify(encode_plan(stored), 2));
            if (reason)
                out.failed.push_back({std::move(file), std::move(*reason)});
            else
                out.written.push_back(std::move(file));
        }
        return out;
    });
}

SupplyResult<Plan> load_plan(std::string_view file) {
    return plan_detail::checked(SupplyError::Plan, [&] {
        const auto text = map::detail::read_text(lapilli::fs::from_utf8(file));
        if (!text) throw std::runtime_error(read_failure(file));
        const auto parsed = map::detail::parse_json(*text);
        if (!parsed) throw std::runtime_error("plan file is not valid JSON: " + std::string{file});
        auto plan = decode_plan(*parsed);
        if (!plan)
            throw std::runtime_error("plan file does not match " + std::string{kPlanVersion} +
                                     ": " + std::string{file});
        return std::move(*plan);
    });
}

SupplyResult<std::optional<std::string>> latest_plan_file(std::string_view repo_path) {
    return plan_detail::checked(SupplyError::Io, [&]() -> std::optional<std::string> {
        const auto dir = plan_dir(repo_path);
        std::optional<std::string> newest;
        fs::file_time_type newest_time;
        std::error_code error;
        for (fs::directory_iterator it(lapilli::fs::from_utf8(dir), error);
             !error && it != fs::directory_iterator{}; it.increment(error)) {
            const auto name = lapilli::fs::to_utf8(it->path().filename());
            if (!name.ends_with(".json")) continue;
            // A file that vanished since the listing is simply not a candidate.
            std::error_code missing;
            const auto time = fs::last_write_time(it->path(), missing);
            if (missing) continue;
            auto file = project::path::join(dir, name);
            if (newest && (time < newest_time ||
                           (time == newest_time && plan_detail::compare(file, *newest) >= 0)))
                continue;
            newest = std::move(file);
            newest_time = time;
        }
        return newest;
    });
}
} // namespace anatomia::supply
