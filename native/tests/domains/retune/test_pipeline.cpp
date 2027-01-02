#include "core/analyze.hpp"
#include "domains/retune/graph_stats.hpp"
#include "domains/retune/pipeline.hpp"
#include "domains/retune/screens.hpp"
#include "fs/fixture_paths.hpp"
#include "fs/test_tree.hpp"
#include "retune_cases.hpp"

#include <cmath>
#include <filesystem>
#include <limits>

namespace anatomia::domains::retune {
namespace {
using fs::test::TestTree;

// Replay the recorded completions in order and keep the prompts which asked for them.
struct Replay {
    const Json& completions;
    const Json& order;
    std::vector<std::string> prompts{};

    LLMClient client() {
        return [this](std::string_view prompt) -> Expected<std::string, DomainDiagnostic> {
            LAPILLI_CHECK(prompts.size() < order.size());
            const auto at = order.at(prompts.size()).get<std::size_t>();
            prompts.emplace_back(prompt);
            return completions.at(at).get<std::string>();
        };
    }
};

Json encode(const RetuneReport& report) {
    auto steps = Json::array();
    for (const auto& step : report.steps) {
        Json row{{"step", step.step},
                 {"title", step.title},
                 {"llm", step.llm},
                 {"summary", step.summary}};
        if (step.notes) row["notes"] = *step.notes;
        steps.push_back(std::move(row));
    }
    return {{"project", report.project},
            {"iteration", report.iteration},
            {"taxonomy", cases::taxonomy(report.taxonomy)},
            {"steps", steps},
            {"written", report.written},
            {"ontologyDir", report.ontology_dir},
            {"haltForHuman", report.halt_for_human},
            {"humanReviewNotes", report.human_review_notes}};
}
Json masked(const RetuneReport& report, const std::string& root) {
    auto value = encode(report);
    const auto dir =
        fs::test::fixture_path(value.at("ontologyDir").get<std::string>(), root, "<REPO>");
    LAPILLI_CHECK(dir);
    value["ontologyDir"] = *dir;
    return value;
}

RetuneOptions options_from(const Json& input) {
    RetuneOptions options;
    // JSON has no NaN: the recorder leaves a null in its place.
    const auto number = [&input](const char* key) -> std::optional<double> {
        if (!input.contains(key)) return std::nullopt;
        const auto& value = input.at(key);
        return value.is_null() ? std::numeric_limits<double>::quiet_NaN() : value.get<double>();
    };
    options.large_percentile = number("largePercentile");
    options.max_modules_per_domain = number("maxModulesPerDomain");
    options.min_nodes_per_module = number("minNodesPerModule");
    if (input.contains("now")) options.now = input.at("now").get<std::string>();
    return options;
}

std::optional<DomainReviewSummary> review_from(const Json& input) {
    if (input.is_null()) return std::nullopt;
    DomainReviewSummary review;
    for (const auto& row : input.at("domains"))
        review.domains.push_back({row.at("domain"), row.at("internalEdges"),
                                  row.at("boundaryEdges"), row.at("cohesion").get<double>()});
    for (const auto& row : input.at("boundaryDrift")) {
        auto& finding =
            review.boundary_drift.emplace_back(DomainReviewDriftFinding{row.at("name"),
                                                                        row.at("file"),
                                                                        row.at("line"),
                                                                        row.at("domain"),
                                                                        row.at("suggested"),
                                                                        {}});
        for (const auto& vote : row.at("votes"))
            finding.votes.push_back({vote.at("domain"), vote.at("count")});
    }
    return review;
}

core::AnalysisContext analyzed(const std::string& root) {
    core::AnalyzeOptions quiet;
    quiet.quiet = true;
    auto context = core::analyze(root, quiet);
    LAPILLI_CHECK(context.has_value());
    return std::move(*context);
}
void restore(const TestTree& tree, const Json& files) {
    for (const auto& [path, bytes] : files.items()) tree.write(path, bytes.get<std::string>());
}

constexpr auto kPasses =
    "three passes ask the recorded prompts and write the same report and files as Node";
LAPILLI_TEST(kPasses) {
    const TestTree tree;
    const auto data = cases::read("pass.json");
    restore(tree, data.at("files"));
    const auto context = analyzed(tree.root());
    const auto nodes = summarize_nodes(context);
    LAPILLI_CHECK(nodes.has_value());
    cases::equal(cases::summaries(*nodes), data.at("nodes"));
    const auto screens = detect_screen_plan(context);
    LAPILLI_CHECK(screens.has_value() && screens->plan);
    LAPILLI_CHECK_EQ(data.at("runs").size(), 3U);
    for (const auto& run : data.at("runs")) {
        Replay replay{data.at("completions"), run.at("calls")};
        const auto review = review_from(run.at("review"));
        const auto report =
            run_retune_on_context(context, "harbor", replay.client(),
                                  options_from(run.at("options")), review ? &*review : nullptr);
        if (!report) throw lapilli::test::Failure(report.error().message);
        cases::equal(replay.prompts, run.at("prompts"));
        cases::equal(masked(*report, tree.root()), run.at("report"));
        std::size_t written = 0;
        for (const auto& entry : std::filesystem::recursive_directory_iterator(tree.root()))
            if (entry.is_regular_file()) ++written;
        LAPILLI_CHECK_EQ(written, data.at("files").size() + run.at("files").size());
        for (const auto& [path, bytes] : run.at("files").items())
            LAPILLI_CHECK_EQ(lapilli::fs::read_file_or_throw(tree.file(path), 1U << 20),
                             bytes.get<std::string>());
    }
    Replay replay{data.at("completions"), data.at("whole").at("calls")};
    const auto whole = run_retune(tree.root(), "again", replay.client());
    LAPILLI_CHECK(whole.has_value());
    cases::equal(masked(*whole, tree.root()), data.at("whole").at("report"));
}

constexpr auto kFailure = "a rejected completion ends the pass with Node's message and no files";
LAPILLI_TEST(kFailure) {
    const TestTree tree;
    const auto data = cases::read("pass.json");
    restore(tree, data.at("files"));
    const auto failed = run_retune(tree.root(), "harbor",
                                   [](std::string_view) -> Expected<std::string, DomainDiagnostic> {
                                       return std::string{"nothing"};
                                   });
    LAPILLI_CHECK(!failed && failed.error().code == RetuneError::InvalidJson);
    LAPILLI_CHECK_EQ(failed.error().message, data.at("failure").get<std::string>());
    LAPILLI_CHECK(!std::filesystem::exists(tree.file(".anatomia")));
}
} // namespace
} // namespace anatomia::domains::retune
