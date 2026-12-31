#include "cli/common_args.hpp"

#include "core/analyze.hpp"
#include "project/manager.hpp"
#include "project/paths.hpp"
#include "project/query_adapters.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <cmath>
#include <limits>
#include <utility>

namespace anatomia::cli {
namespace {
Unexpected<Error> invalid(std::string message) {
    return Unexpected{Error{"anatomia: " + std::move(message)}};
}

// Reads argv like the loop in parseArgs(): a flag consumes the next word, whatever it is.
class Reader {
public:
    explicit Reader(Arguments args) : args_(args) {}
    [[nodiscard]] bool done() const noexcept { return args_.empty(); }
    [[nodiscard]] std::optional<std::string_view> peek() const {
        if (args_.empty()) return std::nullopt;
        return args_.front();
    }
    std::optional<std::string> next() {
        if (args_.empty()) return std::nullopt;
        std::string word{args_.front()};
        args_ = args_.subspan(1);
        return word;
    }

private:
    Arguments args_;
};

std::optional<std::string> CommonArgs::* value_flag(std::string_view flag) {
    if (flag == "--diff" || flag == "-d") return &CommonArgs::diff;
    if (flag == "--file" || flag == "-f") return &CommonArgs::file;
    if (flag == "--task" || flag == "-t") return &CommonArgs::task;
    if (flag == "--project" || flag == "-p") return &CommonArgs::project;
    if (flag == "--output" || flag == "-o") return &CommonArgs::output;
    if (flag == "--baseline") return &CommonArgs::baseline;
    if (flag == "--write-baseline") return &CommonArgs::write_baseline;
    if (flag == "--base") return &CommonArgs::base;
    return nullptr;
}

bool CommonArgs::* switch_flag(std::string_view flag) {
    if (flag == "--by-layer") return &CommonArgs::by_layer;
    if (flag == "--unrooted") return &CommonArgs::unrooted;
    if (flag == "--frontier") return &CommonArgs::frontier;
    if (flag == "--json" || flag == "-j") return &CommonArgs::json;
    if (flag == "--enforce-dual-layer-domain-gate")
        return &CommonArgs::enforce_dual_layer_domain_gate;
    return nullptr;
}

std::optional<Error> read_mode(CommonArgs& result, bool exporting, Reader& reader) {
    const auto value = reader.next().value_or("");
    if (exporting) {
        if (value != "graph" && value != "entrypoints")
            return Error{"anatomia: Invalid --mode \"" + value +
                         "\". Expected: graph | entrypoints"};
        result.export_entrypoints = value == "entrypoints";
        return std::nullopt;
    }
    result.mode = project::detail::match_mode(value);
    if (result.mode) return std::nullopt;
    return Error{"anatomia: Invalid --mode \"" + value +
                 "\". Expected: exact | prefix | substring"};
}

// A word with a separator or a leading dot is a repository. Anything else is a project id.
std::optional<Error> read_export_target(CommonArgs& result, const std::string& word) {
    if (word.find_first_of("/\\") == std::string::npos && !word.starts_with('.')) {
        result.project = word;
        return std::nullopt;
    }
    auto path = project::path::resolve(word);
    if (!path) return Error{std::string{node_path::to_string(path.error())}};
    result.repo = std::move(*path);
    return std::nullopt;
}
} // namespace

double parse_int(std::string_view text) {
    const auto trimmed = lapilli::text::js_trim_start(text);
    const auto sign = trimmed.starts_with('+') || trimmed.starts_with('-') ? 1U : 0U;
    const auto end = trimmed.find_first_not_of("0123456789", sign);
    if (trimmed.size() == sign || end == sign) return std::numeric_limits<double>::quiet_NaN();
    return lapilli::js_math::js_to_number(std::string_view{trimmed}.substr(0, end));
}

Expected<CommonArgs, Error> parse_common(std::string_view subcommand, Arguments args) {
    auto cwd = project::path::resolve(".");
    if (!cwd) return invalid(std::string{node_path::to_string(cwd.error())});
    CommonArgs result;
    result.repo = std::move(*cwd);
    const bool exporting = subcommand == "export-graph";
    const bool lookup =
        subcommand == "find" || subcommand == "callers" || subcommand == "callees";
    Reader reader{args};
    while (!reader.done()) {
        const auto flag = reader.next().value_or("");
        std::optional<Error> error;
        if (const auto member = value_flag(flag)) {
            result.*member = reader.next();
        } else if (const auto toggle = switch_flag(flag)) {
            result.*toggle = true;
        } else if (flag == "--repo" || flag == "-r") {
            if (auto repo = reader.next()) result.repo = std::move(*repo);
        } else if (flag == "--mode") {
            error = read_mode(result, exporting, reader);
        } else if (flag == "--entry" && subcommand == "entrypoints") {
            result.entry_ref = reader.next();
        } else if (flag == "--limit") {
            result.limit = parse_int(reader.next().value_or(""));
        } else if (flag == "--max-depth") {
            const auto depth = parse_int(reader.next().value_or(""));
            if (!std::isfinite(depth) || depth < 1)
                return invalid("--max-depth expects a positive integer");
            constexpr auto kMax = static_cast<double>(std::numeric_limits<std::ptrdiff_t>::max());
            result.scene_max_depth = depth >= kMax ? std::numeric_limits<std::size_t>::max()
                                                   : static_cast<std::size_t>(depth);
        } else if (flag == "--plan") {
            const auto value = reader.peek();
            result.plan_path =
                value && !value->starts_with('-') ? reader.next() : std::optional<std::string>{""};
        } else if (exporting && !flag.starts_with('-')) {
            error = read_export_target(result, flag);
        } else if (lookup && !flag.starts_with('-') && result.symbol.empty()) {
            result.symbol = flag;
        }
        if (error) return Unexpected{std::move(*error)};
    }
    return result;
}

Result with_context(const CommonArgs& args,
                    const std::function<Result(const core::AnalysisContext&)>& run) {
    if (args.project && !args.project->empty()) {
        auto manager = project::ProjectManager::load();
        if (!manager) return Unexpected{Error{manager.error().message}};
        const auto context = manager->get_context(args.project);
        if (!context) return Unexpected{Error{context.error().message}};
        return run(**context);
    }
    const auto context = core::analyze(args.repo);
    if (!context) return Unexpected{Error{context.error().message}};
    return run(*context);
}

Result observed(std::string_view command, std::string_view action, std::string_view repo,
                std::optional<std::string_view> project, const std::function<Result()>& run) {
    return detail::observed(command, action, repo, project, run);
}

Result json_output(const lapilli::Json& value, int exit_code) {
    return detail::formatted(value, exit_code);
}

} // namespace anatomia::cli
