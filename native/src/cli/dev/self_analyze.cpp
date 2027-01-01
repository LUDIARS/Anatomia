#include "cli/dev/dev.hpp"
#include "cli/dev/sample.hpp"
#include "core/analyze.hpp"
#include "core/verdict.hpp"
#include "dag/measure.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <functional>

namespace anatomia::cli::dev {
namespace {
using lapilli::Json;

struct Record {
    std::string name;
    std::size_t occurrence = 0;
    std::string file;
    std::string relative;
    std::string hash;
    // Opening parentheses of the normalized body, close to its number of syntax nodes.
    std::size_t complexity = 0;
};
struct Corpus {
    std::size_t files = 0;
    std::size_t parsed = 0;
    Json skipped = Json::array();
    std::vector<Record> records;
};

std::string posix(std::string value) {
    std::ranges::replace(value, '\\', '/');
    return value;
}
std::string relative_to(const std::string& root, const std::string& file) {
    auto relative = path::relative(root, file);
    return posix(relative ? std::move(*relative) : file);
}
Lang language_of(const std::string& file) {
    return lapilli::text::ascii_lower(path::extname(file)) == ".tsx" ? Lang::Tsx : Lang::TypeScript;
}

// Production modules only: tests hold many nearly equal snippets.
bool is_excluded(const std::string& file) {
    const auto normalized = posix(file);
    if (normalized.ends_with(".d.ts")) return true;
    return std::ranges::any_of(lapilli::text::js_split(normalized, "/"), [](const auto& part) {
        return part == "__tests__" || part == "dist" || part == "node_modules";
    });
}

Corpus collect(const std::string& root, const std::string& source_dir) {
    constexpr std::array<std::string_view, 2> kSources{".ts", ".tsx"};
    Corpus corpus;
    for (const auto& file : list_files(source_dir, kSources)) {
        if (is_excluded(file)) continue;
        ++corpus.files;
        const auto source = read_source(file);
        if (!source) {
            corpus.skipped.push_back({{"filePath", file}, {"reason", "read: " + source.error()}});
            continue;
        }
        const auto functions = ranked_functions(*source, language_of(file), file);
        if (!functions) {
            corpus.skipped.push_back(
                {{"filePath", file}, {"reason", "parse: " + functions.error()}});
            continue;
        }
        ++corpus.parsed;
        const auto relative = relative_to(root, file);
        for (const auto& [fn, occurrence, normalized] : *functions)
            corpus.records.push_back(
                {fn.name, occurrence, posix(file), relative, fn.id->value,
                 static_cast<std::size_t>(std::ranges::count(normalized, '('))});
    }
    return corpus;
}

std::optional<std::string> hash_with_comment(const Record& record) {
    const auto source = read_source(record.file);
    if (!source) return std::nullopt;
    const auto lang = language_of(record.file);
    const auto edited = dag::insert_body_comment(*source, lang, record.name, record.occurrence);
    if (!edited || !*edited) return std::nullopt;
    const auto hash =
        dag::hash_named_snippet(**edited, lang, record.name, record.file, record.occurrence);
    return hash ? *hash : std::nullopt;
}

Json comment_insertion(std::span<const Record> records) {
    constexpr std::size_t kSample = 200;
    constexpr std::size_t kExamples = 3;
    std::size_t ok = 0;
    std::size_t bad = 0;
    std::size_t skipped = 0;
    std::vector<std::string> examples;
    for (const auto& record : records.first(std::min(records.size(), kSample))) {
        const auto hash = hash_with_comment(record);
        if (!hash)
            ++skipped;
        else if (*hash == record.hash)
            ++ok;
        else {
            ++bad;
            if (examples.size() < kExamples)
                examples.push_back(record.relative + ":" + record.name);
        }
    }
    return {
        {"ok", ok},
        {"bad", bad},
        {"skip", skipped},
        {"falseInvalidationRate", ratio(static_cast<double>(bad), static_cast<double>(ok + bad))},
        {"note", "same-meaning: insert a comment → hash must not change"},
        {"badExamples", examples}};
}

Json collision_rate(std::span<const Record> records) {
    constexpr std::size_t kSample = 5;
    lapilli::OrderedMap<std::string, lapilli::OrderedSet<std::string>> by_hash;
    for (const auto& record : records) {
        if (!by_hash.has(record.hash)) by_hash.set(record.hash, {});
        by_hash.get(record.hash)->add(record.relative + ":" + record.name);
    }
    double colliding = 0;
    std::size_t groups = 0;
    auto examples = Json::array();
    for (const auto& [hash, keys] : by_hash) {
        if (keys.size() < 2) continue;
        colliding += pairs(keys.size());
        if (++groups > kSample) continue;
        std::vector<std::string> members(keys.begin(), keys.end());
        members.resize(std::min(members.size(), kSample));
        examples.push_back(
            {{"hash", hash}, {"members", members}, {"distinctFunctions", keys.size()}});
    }
    const auto total = pairs(records.size());
    return {{"hashBuckets", by_hash.size()},
            {"distinctFunctions", records.size()},
            {"collidingGroups", groups},
            {"collidingPairs", colliding},
            {"totalPairs", total},
            {"rate", ratio(colliding, total)},
            {"collisionExamples", std::move(examples)}};
}

Json analyze_result(const core::AnalysisContext& context) {
    const auto size = [](const auto& values) { return values ? values->size() : 0; };
    auto domains = Json::array();
    if (context.domains)
        for (const auto& found : *context.domains)
            domains.push_back({{"domain", found.domain},
                               {"implementors", found.implementors.size()},
                               {"violations", found.violations.size()}});
    return {{"functionsInGraph", context.functions.size()},
            {"graphNodes", context.graph.all_nodes().size()},
            {"graphEdges", count_edges(context)},
            {"specClauses", size(context.spec_clauses)},
            {"specLinks", size(context.links)},
            {"skippedByAnalyze", size(context.skipped)},
            {"domains", std::move(domains)}};
}

Json hotspots(std::vector<Record> records, const core::AnalysisContext& context,
              const std::string& root) {
    constexpr std::size_t kComplex = 12;
    constexpr std::size_t kCoupled = 10;
    std::ranges::stable_sort(records, std::greater{}, &Record::complexity);
    auto complex = Json::array();
    for (const auto& record : std::span{records}.first(std::min(records.size(), kComplex)))
        complex.push_back({{"function", record.name},
                           {"file", record.relative},
                           {"astNodeCount", record.complexity}});
    std::vector<std::pair<std::size_t, const FunctionNode*>> fans;
    for (const auto& fn : context.functions) {
        const auto count = fn.id ? context.graph.edges_from(*fn.id).size() : 0;
        if (count > 0) fans.emplace_back(count, &fn);
    }
    std::ranges::stable_sort(fans, std::greater{}, [](const auto& row) { return row.first; });
    auto coupled = Json::array();
    for (const auto& [count, fn] : std::span{fans}.first(std::min(fans.size(), kCoupled))) {
        const auto& file = fn->source_range.file_path;
        coupled.push_back(
            {{"function", fn->name}, {"file", relative_to(root, file)}, {"fanOut", count}});
    }
    return {{"topComplexByAstNodes", std::move(complex)},
            {"topCouplingByFanOut", std::move(coupled)}};
}

Json synthetic_verdict(const core::AnalysisContext& context) {
    constexpr std::string_view kSource = R"(
    function hashCanonical(normalized: string): string {
      const digest = crypto.createHash("sha256").update(normalized).digest("hex");
      return digest.slice(0, 16);
    }
  )";
    const auto verdict = core::build_verdict(context, kSource, "src/synthetic.ts");
    if (!verdict) return {{"error", "Error: " + verdict.error().message}};
    return verdict_summary(*verdict);
}

Result self_analyze() {
    // The script measures the repository which holds it. The command measures the current one.
    const auto root = path::resolve(".", "");
    if (!root) throw Failure{"Error: " + std::string{node_path::to_string(root.error())}};
    const auto source_dir = path::join(*root, "src");
    const auto corpus = collect(*root, source_dir);
    Json report{{"fileCollection",
                 {{"srcDir", posix(source_dir)},
                  {"tsFilesFound", corpus.files},
                  {"note", "excludes __tests__ directories and *.d.ts files"}}},
                {"coverage",
                 {{"tsFilesParsed", corpus.parsed},
                  {"tsFilesSkipped", corpus.skipped.size()},
                  {"functionsExtracted", corpus.records.size()}}}};
    if (!corpus.skipped.empty()) report["skippedFiles"] = corpus.skipped;
    report["hashMeasurement"] = {{"commentInsertion", comment_insertion(corpus.records)},
                                 {"falseCollisionRate", collision_rate(corpus.records)}};
    const auto context = analyze_quietly(source_dir);
    report["analyzeResult"] = analyze_result(context);
    report["hotspots"] = hotspots(corpus.records, context, *root);
    report["verify"] = synthetic_verdict(context);
    return Output{.output = lapilli::json::stringify(report, 2)};
}
} // namespace

Result cmd_self_analyze(Arguments) { return guarded(self_analyze); }

} // namespace anatomia::cli::dev
