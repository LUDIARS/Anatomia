#include "domains/core/error.hpp"
#include "domains/retune/graph_stats.hpp"
#include "domains/retune/grouping.hpp"
#include "domains/retune/llm.hpp"
#include "domains/retune/pipeline.hpp"
#include "domains/retune/prompts.hpp"
#include "domains/retune/state.hpp"
#include "domains/retune/steps.hpp"
#include "retune_cases.hpp"

#include <array>
#include <stdexcept>

namespace anatomia::domains::retune {
namespace {

using Strings = std::vector<std::string>;

DomainReviewSummary review_summary(const Json& input) {
    DomainReviewSummary review;
    for (const auto& row : input.at("domains")) {
        auto& stat = review.domains.emplace_back();
        stat.domain = row.at("domain").get<std::string>();
        stat.internal_edges = row.at("internalEdges");
        stat.boundary_edges = row.at("boundaryEdges");
        if (!row.at("cohesion").is_null()) stat.cohesion = row.at("cohesion").get<double>();
    }
    for (const auto& row : input.at("boundaryDrift")) {
        DomainReviewDriftFinding drift{row.at("name"),   row.at("file"),      row.at("line"),
                                       row.at("domain"), row.at("suggested"), {}};
        for (const auto& vote : row.at("votes"))
            drift.votes.push_back({vote.at("domain"), vote.at("count")});
        review.boundary_drift.push_back(std::move(drift));
    }
    for (const auto& row : input.at("overlap")) {
        review.overlap.push_back(
            {row.at("name"), row.at("file"), row.at("line"), row.at("domains")});
    }
    return review;
}

Json logged(const StepLog& log) {
    LAPILLI_CHECK(!log.notes);
    return {{"step", log.step}, {"title", log.title}, {"llm", log.llm}, {"summary", log.summary}};
}

Json skeleton(const DomainStep& step) {
    Json rows = Json::array();
    for (const auto& domain : step.skeleton) {
        Json hints = Json::array();
        for (const auto& hint : domain.module_hints)
            hints.push_back({{"name", hint.name}, {"description", hint.description}});
        rows.push_back(
            {{"name", domain.name}, {"description", domain.description}, {"moduleHints", hints}});
    }
    return {{"skeleton", rows}, {"log", logged(step.log)}};
}

Json assignments(const AssignmentStep& step) {
    Json rows = Json::array();
    for (const auto& item : step.assignments) {
        rows.push_back({{"dir", item.dir},
                        {"domain", item.domain},
                        {"module", item.module},
                        {"confidence", item.confidence}});
    }
    return {{"assignments", rows}, {"log", logged(step.log)}};
}

Json groups(const GroupStep& step) {
    Json rows = Json::array();
    for (const auto& item : step.groups) {
        rows.push_back({{"domain", item.domain},
                        {"module", item.module},
                        {"description", item.description},
                        {"dirs", item.dirs}});
    }
    return {{"groups", rows}, {"log", logged(step.log)}};
}

Json recorded(const RetuneState& state) {
    Json entries = Json::array();
    for (const auto& entry : state.history) {
        entries.push_back({{"iteration", entry.iteration},
                           {"domains", entry.domains},
                           {"modules", entry.modules},
                           {"unassigned", entry.unassigned}});
    }
    return {{"version", RetuneState::kVersion},
            {"project", state.project},
            {"iterations", state.iterations},
            {"history", entries},
            {"lastRunAt", state.last_run_at.value()}};
}

constexpr auto kReplay =
    "Five complete Node prompts, recorded completions and intermediate results";
LAPILLI_TEST(kReplay) {
    const auto data = cases::read("retune.json");
    const auto input = cases::read("taxonomy.json");
    const auto& evidence = data.at("evidence");
    const auto project = evidence.at("project").get<std::string>();
    const auto nodes = cases::nodes(input.at("nodes"));
    const auto dirs = dir_stats(nodes);
    std::size_t calls = 0;
    const LLMClient replay =
        [&](std::string_view prompt) -> Expected<std::string, DomainDiagnostic> {
        const auto& call = data.at("calls").at(calls++);
        LAPILLI_CHECK_EQ(prompt, call.at("prompt").get<std::string>());
        return call.at("raw").get<std::string>();
    };

    const auto first = step1_domains(replay, project, evidence.at("purpose").get<std::string>(),
                                     evidence.at("specHeadings").get<Strings>(), dirs,
                                     evidence.at("screens").get<Strings>());
    if (!first) throw lapilli::test::Failure(first.error().message);
    LAPILLI_CHECK_EQ(calls, 1U);
    cases::equal(skeleton(*first), data.at("first"));
    const auto second = step2_assign(replay, first->skeleton, dirs);
    if (!second) throw lapilli::test::Failure(second.error().message);
    cases::equal(assignments(*second), data.at("second"));
    auto assembly = assemble_from_assignments(project, first->skeleton, second->assignments, dirs);
    auto& taxonomy = assembly.taxonomy;
    cases::equal(Json{{"taxonomy", cases::taxonomy(taxonomy)},
                      {"leftovers", cases::directories(assembly.leftovers)},
                      {"lowConfidence", assembly.low_confidence}},
                 data.at("assembly"));

    const auto third = step3_group(replay, first->skeleton, assembly.leftovers);
    if (!third) throw lapilli::test::Failure(third.error().message);
    cases::equal(groups(*third), data.at("third"));
    const auto covered = apply_groups(taxonomy, third->groups);
    cases::equal(Strings(covered.begin(), covered.end()), data.at("covered"));
    cases::equal(cases::taxonomy(taxonomy), data.at("grouped"));
    const auto review = review_summary(data.at("review"));
    const auto fifth = step5_split(replay, taxonomy, 3, &review);
    if (!fifth) throw lapilli::test::Failure(fifth.error().message);
    cases::equal(logged(*fifth), data.at("fifth").at("log"));
    cases::equal(cases::taxonomy(taxonomy), data.at("split"));
    auto rejected = taxonomy;
    const auto invalid = step6_merge(
        [&](std::string_view) -> Expected<std::string, DomainDiagnostic> {
            return data.at("invalidMerge").get<std::string>();
        },
        rejected, nodes, 3);
    LAPILLI_CHECK(!invalid && invalid.error().code == RetuneError::InvalidJson);
    cases::equal(invalid.error().message, data.at("mergeError"));
    cases::equal(cases::taxonomy(rejected), data.at("rejected"));
    const auto sixth = step6_merge(replay, taxonomy, nodes, 3, &review);
    if (!sixth) throw lapilli::test::Failure(sixth.error().message);
    cases::equal(logged(*sixth), data.at("sixth").at("log"));
    cases::equal(cases::taxonomy(taxonomy), data.at("taxonomy"));
    const auto missing = unassigned_nodes(taxonomy, nodes);
    LAPILLI_CHECK(missing);
    cases::equal(cases::summaries(*missing), data.at("unassigned"));
    LAPILLI_CHECK_EQ(calls, 5U);

    const auto& skipped = data.at("skipped");
    cases::equal(groups(step3_group(replay, first->skeleton, {}).value()), skipped.at(0));
    cases::equal(logged(step5_split(replay, taxonomy, 5).value()), skipped.at(1).at("log"));
    cases::equal(logged(step6_merge(replay, taxonomy, nodes, 0).value()), skipped.at(2).at("log"));
    LAPILLI_CHECK_EQ(calls, 5U);
    cases::equal(cases::taxonomy(taxonomy), data.at("taxonomy"));
    const auto state =
        record_pass({project, 0, std::nullopt, {}}, cases::membership(input.at("membership")),
                    "2020-01-01T00:00:00Z");
    cases::equal(recorded(record_pass(state, taxonomy)), data.at("next"));
    cases::equal(recorded(state), data.at("state"));
}

constexpr auto kLimits =
    "Node UTF-16 excerpt, bounded evidence, nullable cohesion and drift sampling";
LAPILLI_TEST(kLimits) {
    const auto data = cases::read("retune.json");
    auto review = review_summary(data.at("review"));
    cases::equal(review_feedback_notes(review), data.at("notes"));
    const auto first = review.boundary_drift.front();
    review.boundary_drift.assign(21, first);
    cases::equal(review_feedback_notes(review), data.at("sampled"));
    LAPILLI_CHECK(review_evidence_section(&review, std::array<std::string, 1>{"missing"}).empty());
    LAPILLI_CHECK(review_evidence_section(nullptr, {}).empty());
    const auto dirs = dir_stats(cases::nodes(cases::read("taxonomy.json").at("nodes")));
    std::string purpose;
    for (int i = 0; i < 1501; ++i) purpose += "😀";
    cases::equal(step1_prompt("Observatory", purpose, Strings(61, "h"),
                              std::vector<DirStat>(41, dirs.front()), Strings(31, "s")),
                 data.at("limits"));
}

constexpr auto kReplies = "Node fences, balanced strings, singleton arrays and UTF-8 diagnostics";
LAPILLI_TEST(kReplies) {
    const auto data = cases::read("retune.json");
    for (const auto& row : data.at("responses")) {
        const auto raw = row.at("raw").get<std::string>();
        cases::equal(strip_fence(raw), row.at("stripped"));
        cases::equal(extract_json(raw), row.at("extracted"));
        const auto parsed = call_llm_json(
            [&](std::string_view) -> Expected<std::string, DomainDiagnostic> { return raw; },
            "fixture");
        if (row.contains("errorUtf8")) {
            LAPILLI_CHECK(!parsed && parsed.error().code == RetuneError::InvalidJson);
            LAPILLI_CHECK_EQ(parsed.error().message, row.at("errorUtf8").get<std::string>());
        } else {
            LAPILLI_CHECK(parsed);
            cases::equal(*parsed, row.at("value"));
            cases::equal(as_array(*parsed), row.at("array"));
        }
    }
}

constexpr auto kShape = "Node name validation and falsy module assignments";
LAPILLI_TEST(kShape) {
    const auto data = cases::read("retune.json");
    for (const auto& pair : data.at("invalid")) {
        const auto invalid = step1_domains(
            [&](std::string_view) -> Expected<std::string, DomainDiagnostic> {
                return pair.at(0).get<std::string>();
            },
            "fixture", "", {}, {});
        LAPILLI_CHECK(!invalid && invalid.error().code == RetuneError::InvalidJson);
        cases::equal(invalid.error().message, pair.at(1));
    }
    const auto dirs = dir_stats(cases::nodes(cases::read("taxonomy.json").at("nodes")));
    const auto omitted = step2_assign(
        [&](std::string_view) -> Expected<std::string, DomainDiagnostic> {
            return data.at("omitted").get<std::string>();
        },
        {}, dirs);
    LAPILLI_CHECK(omitted);
    cases::equal(assignments(*omitted), data.at("omittedResult"));
}

constexpr auto kFailure = "Failures stay distinct from empty completions and invalid taxonomy";
LAPILLI_TEST(kFailure) {
    const LLMClient fail = [](std::string_view) -> Expected<std::string, DomainDiagnostic> {
        return Unexpected(DomainDiagnostic{DomainError::CompletionFailed, "fixture failure"});
    };
    const auto error = step1_domains(fail, "", "", {}, {});
    LAPILLI_CHECK(!error && error.error().code == RetuneError::Provider);
    LAPILLI_CHECK_EQ(error.error().message, "fixture failure");
    const auto thrown = call_llm_json(
        [](std::string_view) -> Expected<std::string, DomainDiagnostic> {
            throw std::runtime_error("injected");
        },
        "fixture");
    LAPILLI_CHECK(!thrown && thrown.error().code == RetuneError::Provider);
    LAPILLI_CHECK_EQ(thrown.error().message, "injected");
    LAPILLI_CHECK_EQ(to_string(thrown.error().code), "provider");
}

constexpr auto kThresholds = "Configured JavaScript numeric thresholds and inclusive halt";
LAPILLI_TEST(kThresholds) {
    LAPILLI_CHECK_EQ(max_modules_per_domain(), 7.5);
    LAPILLI_CHECK_EQ(min_nodes_per_module(), 4);
    LAPILLI_CHECK_EQ(halt_after_iterations(), 2);
    RetuneState state;
    LAPILLI_CHECK(!should_halt_for_human(state));
    state.iterations = 2;
    LAPILLI_CHECK(should_halt_for_human(state));
}

} // namespace
} // namespace anatomia::domains::retune
