// @spec feature: 決定的コード構造レビュー
// @spec feature: 決定的ドメイン taxonomy レビュー
#include "common/js/node_path.hpp"
#include "context/load_context.hpp"
#include "core/analyze.hpp"
#include "domains/authoring/store.hpp"
#include "domains/core/spec_links.hpp"
#include "domains/program/config.hpp"
#include "fs/test_tree.hpp"
#include "review/index.hpp"
#include "review/json.hpp"
#include "review/pr_diff.hpp"
#include "supply/metrics.hpp"

#include <lapilli/json.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace anatomia::review {
namespace {
using fs::test::TestTree;
constexpr std::string_view kRoot = "<ROOT>";
constexpr std::string_view kProvisional = "provisional-";
constexpr std::size_t kHashLength = 24;

Json oracle(std::string_view section) {
    return lapilli::json::parse(
               lapilli::fs::read_file_or_throw("09/review.json", lapilli::unlimited))
        .at(section);
}

void replace(std::string& text, std::string_view from, std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
}

// Compare the bytes that a consumer reads, including key order. Only the root and its hash vary.
void same(const Json& actual, const Json& expected, const std::string& root) {
    auto text = lapilli::json::stringify(actual, 1);
    const auto quoted = lapilli::json::stringify(root);
    replace(text, quoted.substr(1, quoted.size() - 2), kRoot);
    for (auto at = text.find(kProvisional); at != std::string::npos;
         at = text.find(kProvisional, at + 1))
        text.replace(at + kProvisional.size(), kHashLength, "<HASH>");
    LAPILLI_CHECK_EQ(text, lapilli::json::stringify(expected, 1));
}

core::AnalysisContext analyzed(const TestTree& tree, const Json& sample) {
    // The directory name becomes the project id.
    const auto name = sample.at("name").get<std::string>();
    for (const auto& [path, bytes] : sample.at("tree").items())
        tree.write(name + "/" + path, bytes.get<std::string>());
    core::AnalyzeOptions options;
    options.quiet = true;
    auto context = core::analyze(node_path::posix::join(tree.root(), name), options);
    LAPILLI_CHECK(context.has_value());
    return std::move(context).value();
}

std::vector<domains::EditableDomainDef> definitions(const core::AnalysisContext& ctx) {
    auto loaded =
        domains::load_editable_domains(domains::domains_dir(ctx.repo_path), {.skip_invalid = true});
    LAPILLI_CHECK(loaded.has_value());
    return std::move(loaded).value();
}

std::vector<DomainDefWithSpecs> with_specs(
    const std::vector<domains::EditableDomainDef>& definitions) {
    std::vector<DomainDefWithSpecs> result;
    for (const auto& item : definitions) result.push_back({item.definition->name, item.spec_refs});
    return result;
}

std::optional<double> number(const Json& options, std::string_view key) {
    if (!options.contains(key)) return std::nullopt;
    return options.at(key).get<double>();
}

std::vector<supply::NodeMetrics> metrics_of(const core::AnalysisContext& ctx) {
    supply::DomainMembership membership;
    if (ctx.domains)
        for (const auto& domain : *ctx.domains) membership.set(domain.domain, domain.implementors);
    auto metrics = supply::compute_metrics(ctx.graph, membership);
    LAPILLI_CHECK(metrics.has_value());
    return std::move(metrics).value();
}

Json clauses_json(const std::vector<BusinessDomainGate::Clause>& clauses) {
    auto rows = Json::array();
    for (const auto& clause : clauses)
        rows.push_back(
            {{"id", clause.id}, {"sourceFile", clause.source_file}, {"heading", clause.heading}});
    return rows;
}

Json gate_json(const DualLayerGateResult& gate) {
    return {{"mode", gate.mode == DualLayerGateMode::Enforced ? "enforced" : "advisory"},
            {"pass", gate.pass},
            {"wouldBlock", gate.would_block},
            {"blocking", gate.blocking}};
}

Json dual_layer_json(const DualLayerReview& review) {
    auto program = gate_json(review.program);
    program["unclassifiedAnchors"] = review.program.unclassified_anchors;
    program["businessUnownedAnchors"] = review.program.business_unowned_anchors;
    auto business = gate_json(review.business);
    business["skippedForDependencyOnlyChange"] = review.business.skipped_for_dependency_only_change;
    business["unownedClauses"] = clauses_json(review.business.unowned_clauses);
    business["programUnrefinedClauses"] = clauses_json(review.business.program_unrefined_clauses);
    return {{"program", std::move(program)}, {"business", std::move(business)}};
}

void check_gates(const core::AnalysisContext& ctx, const Json& gates) {
    const auto domains = definitions(ctx);
    auto clauses = ctx.spec_clauses.value_or(std::vector<SpecClause>{});
    for (auto& clause : clauses)
        clause.source_file = fs::to_repo_relative(clause.source_file, ctx.repo_path);
    lapilli::OrderedSet<std::string> anchors;
    for (const auto& fn : ctx.functions) anchors.add(fn.id->value);
    for (const auto& gate : gates) {
        lapilli::OrderedSet<std::string> owned;
        const auto count = gate.at("owned").get<std::size_t>();
        for (std::size_t i = 0; i < std::min(count, ctx.functions.size()); ++i)
            owned.add(ctx.functions.at(i).id->value);
        const auto paths = gate.at("changedPaths").get<std::vector<std::string>>();
        const auto result = build_dual_layer_review({.repo_path = ctx.repo_path,
                                                     .source_revision = "worktree",
                                                     .functions = ctx.functions,
                                                     .changed_anchors = anchors,
                                                     .business_owned_anchors = owned,
                                                     .changed_paths = paths,
                                                     .spec_clauses = clauses,
                                                     .business_domains = domains,
                                                     .mode = gate.at("mode") == "enforced"
                                                                 ? DualLayerGateMode::Enforced
                                                                 : DualLayerGateMode::Advisory});
        same(result ? dual_layer_json(*result) : Json{{"error", result.error().message}},
             gate.at("result"), ctx.repo_path);
    }
}

Json layers_json(const core::AnalysisContext& ctx, const DomainReviewReport& review) {
    const auto config = domains::load_program_domain_config(ctx.repo_path);
    if (!config) return {{"error", config.error().message}};
    const auto report = build_domain_review_by_layer(ctx, review, *config);
    if (!report) return {{"error", report.error().message}};
    return {{"report", to_json(*report)}, {"text", format_domain_review_by_layer(*report)}};
}

Json complexity_json(const FunctionComplexitySnapshot& snapshot) {
    auto rows = Json::array();
    for (const auto& row : snapshot.functions)
        rows.push_back(
            {{"key", row.key},
             {"structuralHash", row.structural_hash ? Json(*row.structural_hash) : Json(nullptr)},
             {"value", row.value}});
    return {{"version", FunctionComplexitySnapshot::kVersion},
            {"metric", FunctionComplexitySnapshot::kMetric},
            {"functions", std::move(rows)}};
}

constexpr auto kReports =
    "Every report, its text, both gates and the snapshot match Node on whole repositories";
LAPILLI_TEST(kReports) {
    const auto samples = oracle("samples");
    LAPILLI_CHECK_EQ(samples.size(), 6U);
    for (const auto& sample : samples) {
        const TestTree tree;
        const auto ctx = analyzed(tree, sample);
        const auto& expected = sample.at("expected");
        std::optional<DomainReviewReport> first;
        for (const auto& row : expected.at("rows")) {
            const auto& options = row.at("options");
            const auto max_list = number(options, "maxList");
            const auto report = build_review(
                ctx, {.top_hotspots = number(options, "topHotspots"), .max_list = max_list});
            LAPILLI_CHECK(report.has_value());
            same(to_json(*report), row.at("report"), ctx.repo_path);
            same(format_review(*report), row.at("text"), ctx.repo_path);
            const auto domains = build_domain_review(
                ctx, {.max_list = max_list,
                      .domain_defs = with_specs(definitions(ctx)),
                      .drift_rounds = max_list == 1 ? std::optional{0.0} : std::nullopt,
                      .ux_critical_domains = std::vector<std::string>{"ui", "missing"}});
            LAPILLI_CHECK(domains.has_value());
            same(to_json(*domains), row.at("domains"), ctx.repo_path);
            same(format_domain_review(*domains), row.at("domainText"), ctx.repo_path);
            if (!first) first = *domains;
        }
        LAPILLI_CHECK(first.has_value());
        same(layers_json(ctx, *first), expected.at("byLayer"), ctx.repo_path);
        check_gates(ctx, expected.at("gates"));
        const auto snapshot =
            build_complexity_snapshot(ctx.repo_path, ctx.functions, metrics_of(ctx));
        LAPILLI_CHECK(snapshot.has_value());
        same(complexity_json(*snapshot), expected.at("complexity"), ctx.repo_path);
        const auto links = domains::build_spec_links(ctx);
        LAPILLI_CHECK(links.has_value());
        auto rows = Json::array();
        for (const auto& link : *links) rows.push_back(domains::to_json(link));
        same(rows, expected.at("specLinks"), ctx.repo_path);
    }
}

constexpr auto kMissingMetric =
    "A function without a metric is an error which names it by its relative path";
LAPILLI_TEST(kMissingMetric) {
    const TestTree tree;
    const auto ctx = analyzed(tree, oracle("samples").at(0));
    const auto snapshot = build_complexity_snapshot(ctx.repo_path, ctx.functions, {});
    LAPILLI_CHECK(!snapshot);
    const auto& fn = ctx.functions.front();
    LAPILLI_CHECK_EQ(snapshot.error().message,
                     "Missing function complexity metric for \"" + fn.name + "\" (" +
                         fs::to_repo_relative(fn.source_range.file_path, ctx.repo_path) + ":" +
                         std::to_string(fn.source_range.start.line) + ")");
}

constexpr auto kDrifts =
    "Ties, propagated labels, shared owners and dangling neighbors drift as in Node";
LAPILLI_TEST(kDrifts) {
    const auto samples = oracle("drifts");
    LAPILLI_CHECK_EQ(samples.size(), 12U);
    for (const auto& sample : samples) {
        const auto ctx =
            tests::context::parse_context(lapilli::json::stringify(sample.at("context")));
        LAPILLI_CHECK(ctx.has_value());
        const auto drifts =
            detect_boundary_drift(ctx->graph, *ctx->domains, {.rounds = number(sample, "rounds")});
        LAPILLI_CHECK(drifts.has_value());
        auto rows = Json::array();
        for (const auto& drift : *drifts) {
            auto votes = Json::array();
            for (const auto& vote : drift.votes)
                votes.push_back({{"domain", vote.domain}, {"count", vote.count}});
            rows.push_back({{"anchor", drift.anchor.value},
                            {"domain", drift.domain},
                            {"suggested", drift.suggested},
                            {"votes", std::move(votes)}});
        }
        same(rows, sample.at("expected"), "drift");
    }
}

constexpr auto kBaselines =
    "A saved baseline hides its findings, and hand-edited files fail or pass as in Node";
LAPILLI_TEST(kBaselines) {
    const auto expected = oracle("baseline");
    const TestTree tree;
    const auto ctx = analyzed(tree, oracle("samples").at(0));
    const auto report = build_review(ctx);
    LAPILLI_CHECK(report.has_value());
    const TestTree other;
    const auto file = lapilli::fs::to_utf8(other.file("baseline.json"));
    LAPILLI_CHECK(save_baseline(file, *report).has_value());
    const auto saved = lapilli::fs::read_file_or_throw(other.file("baseline.json"), 1U << 20);
    LAPILLI_CHECK_EQ(saved, expected.at("saved").get<std::string>());
    LAPILLI_CHECK_EQ(expected.at("rows").size(), 14U);
    for (const auto& row : expected.at("rows")) {
        other.write("baseline.json", row.at("text").get<std::string>());
        const auto baseline = load_baseline(file);
        if (!baseline) {
            same({{"error", baseline.error().message}}, row.at("result"), ctx.repo_path);
            continue;
        }
        const auto all = to_json(apply_baseline(*report, *baseline));
        Json result;
        for (const auto* key :
             {"violations", "structuralDup", "cycles", "domainCoupling", "summary"})
            result[key] = all.at(key);
        same(result, row.at("result"), ctx.repo_path);
    }
    LAPILLI_CHECK(load_baseline(lapilli::fs::to_utf8(other.file("absent.json"))).has_value());
    for (const auto& failure : expected.at("failures")) {
        const auto path =
            node_path::posix::join(other.root(), failure.at("path").get<std::string>());
        const auto result = save_baseline(path, *report);
        LAPILLI_CHECK(!result);
        same(result.error().message, failure.at("error"), other.root());
    }
}

template <class T>
T named(const Json& value, std::initializer_list<T> options) {
    const auto found = std::ranges::find(options, value.get<std::string>(),
                                         [](T option) { return to_string(option); });
    LAPILLI_CHECK(found != options.end());
    return *found;
}

RefactoringSignal signal_of(const Json& value) {
    using enum RefactoringSignalRule;
    using enum RefactoringAction;
    RefactoringSignal signal;
    signal.rule =
        named(value.at("rule"), {Misfit, LowCohesion, LayerViolation, Cycle, StructuralDup});
    signal.action = named(value.at("action"), {Move, SplitModule, BreakCycle, Dedupe, LayerFix});
    for (const auto& target : value.at("targets"))
        signal.targets.push_back({target.at("stableId"), target.at("file"), target.at("line")});
    const auto& evidence = value.at("evidence");
    signal.evidence = {.metric = evidence.at("metric"),
                       .value = evidence.at("value"),
                       .threshold = evidence.at("threshold"),
                       .detail = evidence.at("detail")};
    const auto& radius = value.at("impactRadius");
    signal.impact_radius = {.code_symbols = radius.at("codeSymbols"),
                            .modules = radius.at("modules"),
                            .domains = radius.at("domains")};
    return signal;
}

constexpr auto kProposals = "Proposal identities, their order and the kept duplicate match Node";
LAPILLI_TEST(kProposals) {
    const auto expected = oracle("proposals");
    std::vector<RefactoringSignal> signals;
    for (const auto& value : expected.at("signals")) signals.push_back(signal_of(value));
    for (std::size_t i = 0; i < signals.size(); ++i) {
        const auto id = refactoring_proposal_id(signals.at(i));
        LAPILLI_CHECK(id.has_value());
        LAPILLI_CHECK_EQ(*id, expected.at("ids").at(i).get<std::string>());
    }
    const auto proposals = build_refactoring_proposals(signals);
    LAPILLI_CHECK(proposals.has_value());
    auto rows = Json::array();
    for (const auto& proposal : *proposals) rows.push_back(to_json(proposal));
    same(rows, expected.at("expected"), "proposals");
}

constexpr auto kSummaries =
    "Complexity summaries round and score as in Node, also without functions";
LAPILLI_TEST(kSummaries) {
    const auto rows = oracle("complexity");
    LAPILLI_CHECK_EQ(rows.size(), 7U);
    for (const auto& row : rows) {
        const auto values = row.at("values").get<std::vector<double>>();
        const auto actual = summarize_complexity(values);
        same({{"functions", actual.functions},
              {"averageCyclomatic", actual.average_cyclomatic},
              {"maximumCyclomatic", actual.maximum_cyclomatic},
              {"score", actual.score}},
             row.at("expected"), "complexity");
    }
}
} // namespace
} // namespace anatomia::review
