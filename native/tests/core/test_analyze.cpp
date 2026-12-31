#include "cache/store.hpp"
#include "cache/transcript.hpp"
#include "dag/hash.hpp"
#include "fs/test_tree.hpp"
#include "graph/cache.hpp"
#include "obs/support.hpp"
#include "project/file_cache.hpp"
#include "serialize.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <sstream>

namespace anatomia::tests::core {
namespace {
using anatomia::core::AnalysisContext;
using anatomia::core::AnalysisScope;
using anatomia::core::analyze;
using anatomia::core::AnalyzeOptions;
using anatomia::core::FileAnalysisCache;
using anatomia::core::PriorFiles;
namespace disk = std::filesystem;
namespace files = lapilli::fs;

// Restore all original bytes before changing directories. Expected contexts supply no inputs.
struct Checkout {
    fs::test::TestTree tree;
    disk::path previous = disk::current_path();

    Checkout() {
        std::istringstream rows{
            files::read_file_or_throw("native/tests/fixtures/SHA256SUMS", 65536)};
        std::string digest;
        std::string path;
        std::size_t count = 0;
        while (rows >> digest >> path) {
            LAPILLI_CHECK(path.starts_with("native/tests/fixtures/") && !path.contains(".."));
            const auto bytes = files::read_file_or_throw(path + ".fixture", 1U << 20);
            LAPILLI_CHECK_EQ(dag::sha256_hex(bytes).value(), digest);
            tree.write(path, bytes);
            ++count;
        }
        LAPILLI_CHECK_EQ(count, 42U);
        disk::current_path(tree.root());
    }
    ~Checkout() noexcept {
        std::error_code ec;
        disk::current_path(previous, ec);
    }
    Checkout(const Checkout&) = delete;
    Checkout& operator=(const Checkout&) = delete;
};

AnalysisContext run(std::string_view root, const AnalyzeOptions& options = AnalyzeOptions{}) {
    auto result = analyze(root, options);
    if (!result) throw lapilli::test::Failure(result.error().message);
    LAPILLI_CHECK(result->skipped && result->skipped->empty());
    for (const auto& fn : result->functions)
        LAPILLI_CHECK_EQ(fn.body_ast != nullptr, options.retain_ast);
    return std::move(*result);
}

void compare(const AnalysisContext& context, const std::string& expected) {
    const auto actual = lapilli::json::stringify(serialize(context));
    std::cout << context.repo_path << ": " << context.files.size() << " files, "
              << context.functions.size() << " functions, " << context.graph.raw().nodes.size()
              << " nodes, " << context.graph.raw().edges.size() << " edges, "
              << context.domains->size() << " domains, " << context.spec_clauses->size()
              << " clauses, " << context.links->size() << " links, " << actual.size() << " bytes\n";
    if (actual == expected) return;
    const auto diff = std::ranges::mismatch(actual, expected);
    const auto pos = static_cast<std::size_t>(diff.in1 - actual.begin());
    const auto start = pos > 70 ? pos - 70 : 0;
    throw lapilli::test::Failure("Context differs at byte " + std::to_string(pos) +
                                 "\nNative: " + actual.substr(start, 180) +
                                 "\nNode:   " + expected.substr(start, 180));
}

constexpr auto kDeepFile = "a file nested too deeply is skipped with Node's reason";
LAPILLI_TEST(kDeepFile) {
    const auto depth = lapilli::json::parse(files::read_file_or_throw(
                                                "native/tests/golden/04/main-sync.json", 1U << 20))
                           .at("depth");
    const fs::test::TestTree tree;
    tree.write("deep.cpp", depth.at("deep").get<std::string>());
    tree.write("plain.cpp", "int plain(){return 1;}\n");
    AnalyzeOptions options;
    options.quiet = true;
    const auto context = analyze(tree.root(), options);
    LAPILLI_CHECK(context.has_value() && context->skipped);
    auto actual =
        lapilli::Json{{"skipped", lapilli::Json::array()}, {"functions", lapilli::Json::array()}};
    for (const auto& file : *context->skipped) actual["skipped"].push_back(file.reason);
    for (const auto& fn : context->functions) actual["functions"].push_back(fn.name);
    LAPILLI_CHECK_EQ(actual, depth.at("analysis"));
}

constexpr auto kContract = "Each finished analysis leaves one observation in the log";
LAPILLI_TEST(kContract) {
    const obs::test::Scratch scratch;
    obs::test::set_env("VESTIGIUM_LOGS_DIR", scratch.root.string());
    const fs::test::TestTree tree;
    tree.write("shape.hpp", "inline int side() { return 1; }\n");
    AnalyzeOptions options;
    options.quiet = true;
    LAPILLI_CHECK(analyze(tree.root(), options).has_value());
    obs::test::set_env("VESTIGIUM_LOGS_DIR", "");
    const auto log = files::read_file_or_throw(scratch.root / "contracts.jsonl", 4096);
    LAPILLI_CHECK_EQ(std::ranges::count(log, '\n'), 1);
    const auto event = lapilli::json::parse(log);
    LAPILLI_CHECK_EQ(event.at("msg"), "contract observed");
    LAPILLI_CHECK_EQ(event.at("ctx").at("contract"), "C-4");
    LAPILLI_CHECK_EQ(event.at("ctx").at("id"), "836d3589");
    LAPILLI_CHECK_EQ(event.at("ctx").at("where"), "src/core.ts:396");
}

constexpr auto kAnalyze =
    "Analyze all originals, including recovery trees, and compare every context field in order";
LAPILLI_TEST(kAnalyze) {
    {
        const Checkout repo;
        for (const std::string name : {"market", "recovery"}) {
            const auto actual = run("native/tests/fixtures/" + name);
            const auto path = repo.previous / "native/tests/golden/context" / (name + ".json");
            const auto oracle =
                lapilli::json::parse_strict(files::read_file_or_throw(path, 1U << 24));
            compare(actual, lapilli::json::stringify(oracle));
        }
    }
    // The optional live oracle is supplied only by check_self.mjs, after npm run build.
    if (const auto* self = std::getenv("ANATOMIA_CORE_SELF_ORACLE")) {
        const auto actual = run(".");
        compare(actual, files::read_file_or_throw(files::from_utf8(self), 512U << 20));
    }
}

constexpr auto kIncremental =
    "Prior, disk and graph hits preserve all facts without mutating retained ASTs";
LAPILLI_TEST(kIncremental) {
    const Checkout repo;
    const std::string root = "native/tests/fixtures/market";
    AnalyzeOptions options;
    options.file_cache = std::make_shared<FileAnalysisCache>("store");
    options.graph_cache = std::make_shared<graph::GraphCache>();
    options.detection_cache = cache::create_memory_store();
    options.spec_link_cache = cache::create_memory_store();
    options.transcript = cache::create_jsonl_transcript("hits.jsonl");
    const auto cold = run(root, options);
    const auto warm = run(root, options);
    LAPILLI_CHECK_EQ(&cold.graph.raw(), &warm.graph.raw());
    LAPILLI_CHECK(serialize(cold) == serialize(warm));
    options.transcript->flush();
    const auto events = cache::read_events("hits.jsonl");
    LAPILLI_CHECK_EQ(events.size(), 2 * cold.files.size());
    for (std::size_t i = 0; i < events.size(); ++i) {
        LAPILLI_CHECK(events[i].at("ns") == "perfile");
        LAPILLI_CHECK(events[i].at("hit") == (i >= cold.files.size()));
    }
    options.retain_ast = true;
    const auto live = run(root, options);
    auto prior = std::make_shared<PriorFiles>();
    for (const auto& file : live.files) prior->set(file.path, file);
    options.retain_ast = false;
    options.file_cache.reset();
    options.prior_files = prior;
    const auto reused = run(root, options);
    LAPILLI_CHECK(serialize(cold) == serialize(reused));
    for (const auto& [key, file] : *prior)
        for (const auto& fn : file.functions) LAPILLI_CHECK(fn.body_ast != nullptr);
    AnalysisScope scope;
    scope.paths = std::vector<std::string>{"src\\checkout.ts"};
    scope.spec = false;
    scope.domains = false;
    options.scope = scope;
    const auto partial = run(root, options);
    LAPILLI_CHECK(is_partial_scope(partial.partial));
    LAPILLI_CHECK_EQ(partial.files.size(), 1U);
    LAPILLI_CHECK_EQ(partial.files.front().path, root + "/src/checkout.ts");
    LAPILLI_CHECK(partial.domains->empty() && partial.links->empty() &&
                  partial.spec_clauses->empty());
}
} // namespace
} // namespace anatomia::tests::core
