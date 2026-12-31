#include "cli/dev/sample.hpp"

#include "common/js/regex.hpp"
#include "common/json_records.hpp"
#include "core/analyze.hpp"
#include "dag/extract.hpp"
#include "dag/hash.hpp"
#include "dag/normalize.hpp"
#include "dag/parser.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <filesystem>
#include <map>
#include <system_error>
#include <tuple>

namespace anatomia::cli::dev {
namespace {
namespace disk = std::filesystem;
constexpr std::size_t kMaxSource = 0x1fffffe8;

struct Entry {
    std::string name;
    bool directory;
    bool regular;
};
// One directory as Node lists it: libuv sorts by name bytes, except on Windows.
std::optional<std::vector<Entry>> entries_of(const std::string& dir) {
    std::error_code error;
    std::vector<Entry> entries;
    for (disk::directory_iterator it(lapilli::fs::from_utf8(dir), error);
         !error && it != disk::directory_iterator{}; it.increment(error)) {
        const auto status = it->symlink_status(error);
        if (error) break;
        entries.push_back({lapilli::fs::to_utf8(it->path().filename()), disk::is_directory(status),
                           disk::is_regular_file(status)});
    }
    if (error) return std::nullopt;
#ifndef _WIN32
    std::ranges::sort(entries, {}, &Entry::name);
#endif
    return entries;
}
} // namespace

Result guarded(const std::function<Result()>& run) {
    try {
        return run();
    } catch (const Failure& failure) {
        return Unexpected{Error{failure.message}};
    }
}

std::vector<std::string> list_files(std::string_view dir,
                                    std::span<const std::string_view> extensions) {
    std::vector<std::string> files;
    // Node reads a directory when it is found and visits the last one found first.
    std::vector<std::pair<std::string, std::vector<Entry>>> pending;
    const auto enter = [&pending](std::string path) {
        auto entries = entries_of(path);
        if (entries) pending.emplace_back(std::move(path), std::move(*entries));
        return entries.has_value();
    };
    if (!enter(std::string{dir})) return {};
    while (!pending.empty()) {
        const auto [parent, entries] = std::move(pending.back());
        pending.pop_back();
        for (const auto& entry : entries) {
            auto full = path::join(parent, entry.name);
            if (entry.directory && !enter(full)) return {};
            const auto extension = lapilli::text::ascii_lower(path::extname(entry.name));
            if (entry.regular && std::ranges::find(extensions, extension) != extensions.end())
                files.push_back(std::move(full));
        }
    }
    return files;
}

Expected<std::string, std::string> read_source(const std::string& file) {
    const auto input = lapilli::fs::read_file(lapilli::fs::from_utf8(file), kMaxSource);
    if (input.status == lapilli::fs::ReadStatus::missing)
        return Unexpected{"Error: ENOENT: no such file or directory, open '" + file + "'"};
    if (input.status != lapilli::fs::ReadStatus::ok) return Unexpected{"Error: " + input.error};
    return lapilli::text::sanitize_utf8(input.bytes);
}

Expected<std::vector<RankedFunction>, std::string> ranked_functions(std::string_view source,
                                                                    Lang lang,
                                                                    const std::string& file) {
    const auto tree = dag::parse(lapilli::text::to_utf16(source), lang);
    if (!tree) {
        const bool deep = tree.error().code == dag::DagError::SyntaxTooDeep;
        return Unexpected{(deep ? "SyntaxTooDeepError: " : "Error: ") + tree.error().message};
    }
    auto functions = dag::extract_functions(*tree, file);
    std::ranges::stable_sort(functions, {}, [](const FunctionNode& fn) {
        const auto& start = fn.source_range.start;
        return std::tuple{start.line, start.column};
    });
    std::map<std::string, std::size_t> seen;
    std::vector<RankedFunction> ranked;
    for (auto& fn : functions) {
        const auto occurrence = seen[fn.name]++;
        if (!fn.body_ast) continue;
        auto normalized = dag::normalize(*fn.body_ast);
        if (!dag::assign_anchor_id(fn, normalized)) continue;
        ranked.push_back({std::move(fn), occurrence, std::move(normalized)});
    }
    return ranked;
}

std::size_t count_edges(const core::AnalysisContext& context) {
    std::size_t edges = 0;
    for (const auto& node : context.graph.all_nodes())
        edges += context.graph.edges_from(node.id).size();
    return edges;
}

core::AnalysisContext analyze_quietly(std::string_view root) {
    core::AnalyzeOptions options;
    options.quiet = true;
    return unwrap(core::analyze(root, options));
}

lapilli::Json verdict_summary(const Verdict& verdict) {
    auto gates = lapilli::Json::array();
    for (const auto& gate : verdict.gates)
        gates.push_back({{"gate", records::name(gate.gate)}, {"pass", gate.pass}});
    lapilli::Json result{{"pass", verdict.pass}, {"gates", std::move(gates)}};
    result["suggestion"] =
        verdict.suggestion ? lapilli::Json(*verdict.suggestion) : lapilli::Json();
    return result;
}

double pairs(std::size_t count) noexcept {
    const auto n = static_cast<double>(count);
    return n * (n - 1) / 2;
}

double ratio(double part, double whole) noexcept { return whole == 0 ? 0 : part / whole; }

std::string collapse_spaces(std::string_view text) {
    auto spaces = unwrap(js::Regex::compile(R"(\s+)", "g"));
    return lapilli::text::js_trim(
        lapilli::text::to_utf8(unwrap(spaces.replace(text, std::string_view{" "}))));
}

} // namespace anatomia::cli::dev
