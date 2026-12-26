// @spec C++ code-level static checks
#include "code_checks/code_check_cli.hpp"

#include "code_checks/families.hpp"
#include "code_checks/format.hpp"
#include "code_checks/matching.hpp"
#include "code_checks/report.hpp"
#include "code_checks/run.hpp"
#include "common/js/node_path.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>

namespace anatomia::code_checks {
namespace {
#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif
namespace fs = std::filesystem;
using lapilli::fs::from_utf8;
using lapilli::fs::to_utf8;
using Paths = std::vector<std::string>;
constexpr std::string_view kUsage =
    "usage: anatomia code-check [<path>...] [--repo <root>] [--files-from <file|->] [--json] "
    "[--fail-on error|warning|info|none]";
struct Args {
    std::string repo;
    Paths paths;
    std::optional<std::string> list;
    bool json = false;
    std::optional<Severity> threshold = Severity::Error;
};
std::string checked_path(Expected<std::string, node_path::PathError> result) {
    if (!result) throw std::runtime_error(std::string(node_path::to_string(result.error())));
    if (result->contains('\0')) throw std::runtime_error("invalid file path");
    return std::move(*result);
}
std::optional<Severity> fail_level(std::string_view value) {
    if (value == "none") return {};
    if (value == "error") return Severity::Error;
    if (value == "warning") return Severity::Warning;
    if (value == "info") return Severity::Info;
    throw std::invalid_argument("--fail-on must be error, warning, info or none");
}
// Command-specific options take precedence over the shared CLI conventions.
Args parse_args(std::span<const std::string_view> argv, std::string_view cwd) {
    Args args;
    args.repo = cwd;
    for (std::size_t i = 0; i < argv.size(); ++i) {
        const auto token = argv[i];
        const auto value = [&] {
            if (++i == argv.size())
                throw std::invalid_argument(std::string(token) + " needs a value");
            return argv[i];
        };
        if (token == "--repo")
            args.repo = checked_path(path::resolve(cwd, value()));
        else if (token == "--json")
            args.json = true;
        else if (token == "--files-from")
            args.list = value();
        else if (token == "--fail-on")
            args.threshold = fail_level(value());
        else if (token.starts_with('-'))
            throw std::invalid_argument("unknown flag " + std::string(token));
        else
            args.paths.emplace_back(token);
    }
    return args;
}
std::string read_text(const std::string& name) {
    return lapilli::text::sanitize_utf8(
        lapilli::fs::read_file_or_throw(from_utf8(name), 0x1fffffe8));
}
// The list file is relative to cwd, its entries are relative to the repository.
void append_paths(Args& args, std::string_view cwd) {
    if (args.list && !args.list->empty()) {
        const auto text = *args.list == "-"
                              ? lapilli::text::sanitize_utf8(
                                    std::string(std::istreambuf_iterator<char>(std::cin), {}))
                              : read_text(checked_path(path::resolve(cwd, *args.list)));
        for (const auto line : matching::split_lines(text)) {
            auto name = lapilli::text::js_trim(line);
            if (!name.empty()) args.paths.push_back(std::move(name));
        }
    }
    if (args.paths.empty()) args.paths.emplace_back(".");
}
Paths sorted_children(const fs::path& parent) {
    Paths names;
    for (const auto& entry : fs::directory_iterator(parent)) {
        const auto name = to_utf8(entry.path().filename());
        if ((name == ".git" || name == "node_modules") && fs::is_directory(entry.symlink_status()))
            continue;
        names.push_back(name);
    }
    std::ranges::sort(names);
    std::stable_sort(names.begin(), names.end(), [](const auto& lhs, const auto& rhs) {
        return matching::compare_names(lhs, rhs) < 0;
    });
    return names;
}
// Depth-first order is observable in parseErrors. Follow stat like the Node adapter.
void collect_files(const std::string& root, Paths& files, js::Regex& extension) {
    Paths stack{root};
    while (!stack.empty()) {
        const auto file = std::move(stack.back());
        stack.pop_back();
        const auto path_name = from_utf8(file);
        const auto info = fs::status(path_name);
        if (!fs::exists(info))
            throw fs::filesystem_error("stat", path_name,
                                       std::make_error_code(std::errc::no_such_file_or_directory));
        if (fs::is_regular_file(info) && matching::require_match_result(extension.test(file)))
            files.push_back(file);
        if (!fs::is_directory(info)) continue;
        const auto entries = sorted_children(path_name);
        for (auto it = entries.rbegin(); it != entries.rend(); ++it)
            stack.push_back(path::join(file, *it));
    }
}
std::string display_name(const std::string& repo, const std::string& file) {
    auto name = checked_path(path::relative(repo, file));
    if (name.empty() || name.starts_with("..") || path::is_absolute(name)) name = file;
    std::ranges::replace(name, '\\', '/');
    return name;
}
std::vector<SourceInput> collect_sources(const Args& args) {
    auto extension = matching::compile_pattern(cpp_extensions, "i");
    Paths files;
    for (const auto& name : args.paths) {
        try {
            collect_files(checked_path(path::resolve(args.repo, name)), files, extension);
        } catch (const fs::filesystem_error& error) {
            // A changed-file list can include files deleted in this revision.
            if (!args.list || error.code() != std::errc::no_such_file_or_directory) throw;
        }
    }
    std::vector<SourceInput> result;
    std::set<std::string> seen;
    for (const auto& file : files) {
        if (seen.insert(file).second)
            result.push_back({display_name(args.repo, file), read_text(file)});
    }
    return result;
}
} // namespace
Expected<CodeCheckCliResult, CodeCheckDiagnostic> run_code_check_cli(
    std::span<const std::string_view> argv, std::optional<std::string_view> cwd) noexcept {
    try {
        const auto directory = cwd ? std::string(*cwd) : to_utf8(fs::current_path());
        auto args = parse_args(argv, directory);
        const auto config = load_code_check_config(args.repo, default_severities().keys());
        if (!config) return CodeCheckCliResult{2, config.error().message};
        append_paths(args, directory);
        const auto report = run_code_checks(collect_sources(args), *config);
        if (!report) return Unexpected(report.error());
        const bool fail =
            args.threshold && std::ranges::any_of(report->findings, [&](const CodeFinding& item) {
                return item.severity >= *args.threshold;
            });
        return CodeCheckCliResult{
            fail ? 1 : 0, args.json
                              ? lapilli::json::stringify(report_json(*report), 2)
                              : lapilli::text::js_trim_end(format_code_check_report(*report))};
    } catch (const std::invalid_argument& error) {
        return CodeCheckCliResult{2, std::string(error.what()) + "\n" + std::string(kUsage)};
    } catch (const std::exception& error) {
        return Unexpected(CodeCheckDiagnostic{CodeCheckError::ReadFailed, error.what()});
    }
}
} // namespace anatomia::code_checks
