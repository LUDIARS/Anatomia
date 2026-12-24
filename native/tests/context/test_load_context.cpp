// Domain: static-anatomy
#include "context/load_context.hpp"
#include "domains/core/detect.hpp"
#include "domains/core/ontology.hpp"
#include "project/manager.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace anatomia::tests::context {
namespace {

static_assert(std::is_same_v<core::DetectionResult, domains::DetectionResult>);
static_assert(std::is_same_v<core::DomainRole, domains::DomainRole>);
static_assert(std::is_same_v<core::BuiltinMode, domains::BuiltinMode>);
static_assert(std::is_same_v<core::BuiltinSelection, domains::BuiltinSelection>);
static_assert(std::is_same_v<decltype(core::AnalysisContext::domains),
                             std::optional<decltype(domains::DetectionPartition::domains)>>);
static_assert(std::is_same_v<decltype(core::AnalysisContext::policy_results),
                             std::optional<decltype(domains::DetectionPartition::policy_results)>>);
static_assert(std::is_same_v<decltype(core::AnalyzeOptions::builtins),
                             decltype(domains::LoadOntologyOptions::builtins)>);
static_assert(std::is_convertible_v<const graph::InMemoryCodeGraph&, const graph::CodeGraphQuery&>);
static_assert(std::is_same_v<decltype(project::ProjectManager::load()),
                             project::ProjectResult<project::ProjectManager>>);
static_assert(std::is_same_v<decltype(core::analyze("repo")),
                             Expected<core::AnalysisContext, core::AnalysisError>>);
static_assert(std::is_same_v<decltype(std::declval<project::ProjectManager&>().get_context()),
                             project::ProjectResult<project::ProjectManager::Context>>);

Json original(const std::string& path) {
    return lapilli::json::parse(
        lapilli::fs::read_file_or_throw(path, lapilli::json::JsonLimits{}.max_bytes));
}

void check_edges(const std::vector<Edge>& edges, const Json& expected) {
    LAPILLI_CHECK_EQ(edges.size(), expected.size());
    for (std::size_t i = 0; i < edges.size(); ++i) {
        const auto& entry = expected.at(i);
        LAPILLI_CHECK_EQ(edges[i].from.value, entry.at("from").get<std::string>());
        LAPILLI_CHECK_EQ(edges[i].to.value, entry.at("to").get<std::string>());
        const auto kind = entry.at("kind").get<std::string>();
        LAPILLI_CHECK((kind == "calls" && edges[i].kind == EdgeKind::Calls) ||
                      (kind == "reads" && edges[i].kind == EdgeKind::Reads));
    }
}

void check_index(const graph::CodeGraph::Adjacency& index, const Json& entries) {
    LAPILLI_CHECK_EQ(index.size(), entries.size());
    std::size_t i = 0;
    for (const auto& [id, edges] : index) {
        const auto& pair = entries.at(i++);
        LAPILLI_CHECK_EQ(id.value, pair.at(0).get<std::string>());
        check_edges(edges, pair.at(1));
    }
}

// Walk in source order so every function, including the recovered ones, checks the same
// identity in the file, the flattened list and the two ordered graph indexes.
void check_snapshot(const core::AnalysisContext& ctx, const Json& expected) {
    LAPILLI_CHECK_EQ(ctx.repo_path, expected.at("repoPath").get<std::string>());
    LAPILLI_CHECK(ctx.project_profile.has_value());
    LAPILLI_CHECK_EQ(ctx.project_profile->default_graph_view, project::GraphViewMode::Class);
    LAPILLI_CHECK(ctx.semantic_linked == false);
    LAPILLI_CHECK(!ctx.partial);
    LAPILLI_CHECK(ctx.policy_results && ctx.policy_results->empty());
    LAPILLI_CHECK(ctx.skipped && ctx.skipped->empty());

    const auto& graph = ctx.graph.raw();
    const auto& raw = expected.at("graph");
    check_edges(graph.edges, raw.at("edges"));
    check_index(graph.adjacency, raw.at("adjacency"));
    check_index(graph.reverse_adjacency, raw.at("reverseAdjacency"));
    LAPILLI_CHECK_EQ(graph.nodes.size(), raw.at("nodes").size());
    LAPILLI_CHECK_EQ(ctx.files.size(), expected.at("files").size());
    LAPILLI_CHECK_EQ(ctx.functions.size(), expected.at("functions").size());
    std::size_t file_index = 0;
    std::size_t fn_index = 0;
    for (const auto& file : ctx.files) {
        const auto& source = expected.at("files").at(file_index++);
        LAPILLI_CHECK_EQ(file.path, source.at("path").get<std::string>());
        LAPILLI_CHECK_EQ(file.hash.value(), source.at("hash").get<std::string>());
        LAPILLI_CHECK_EQ(file.content_hash.value(), source.at("contentHash").get<std::string>());
        LAPILLI_CHECK_EQ(file.functions.size(), source.at("functions").size());
        LAPILLI_CHECK(file.reference_syntax.has_value());
        for (const auto& fn : file.functions) {
            const auto& global = ctx.functions.at(fn_index);
            LAPILLI_CHECK(fn.id && fn.id == global.id);
            LAPILLI_CHECK_EQ(fn.id->value,
                             expected.at("functions").at(fn_index).at("id").get<std::string>());
            LAPILLI_CHECK_EQ(fn.id->value, raw.at("nodes").at(fn_index).at(0).get<std::string>());
            LAPILLI_CHECK_EQ(fn.source_range.file_path, file.path);
            LAPILLI_CHECK(!fn.body_ast && !global.body_ast);
            LAPILLI_CHECK_EQ(std::get<FunctionEdgeInfo>(fn.edge_info).anchor_id, *fn.id);
            const auto* node = ctx.graph.get_node(*fn.id);
            LAPILLI_CHECK(node != nullptr);
            LAPILLI_CHECK_EQ(node->name, global.name);
            LAPILLI_CHECK_EQ(node->source_range.start.column, fn.source_range.start.column);
            ++fn_index;
        }
    }
    LAPILLI_CHECK_EQ(fn_index, ctx.functions.size());
    LAPILLI_CHECK_EQ(graph.nodes.size(), fn_index);
    LAPILLI_CHECK_EQ(graph.nodes.keys(), graph.adjacency.keys());
    LAPILLI_CHECK_EQ(graph.nodes.keys(), graph.reverse_adjacency.keys());
    LAPILLI_CHECK(ctx.links && ctx.spec_clauses);
    LAPILLI_CHECK_EQ(ctx.links->size(), expected.at("links").size());
    LAPILLI_CHECK_EQ(ctx.spec_clauses->size(), expected.at("specClauses").size());
    for (std::size_t i = 0; i < ctx.links->size(); ++i) {
        LAPILLI_CHECK_EQ(ctx.links->at(i).to,
                         expected.at("links").at(i).at("to").get<std::string>());
        LAPILLI_CHECK_EQ(ctx.spec_clauses->at(i).id,
                         expected.at("specClauses").at(i).at("id").get<std::string>());
    }
}

} // namespace

constexpr char kMarketTest[] = "market preserves order, typed methods, references and domain rules";
LAPILLI_TEST(kMarketTest) {
    const auto ctx = load_context("market.json");
    LAPILLI_CHECK(ctx.has_value());
    check_snapshot(*ctx, original("market.json"));
    LAPILLI_CHECK_EQ(ctx->files.size(), 18U);
    LAPILLI_CHECK_EQ(ctx->functions.size(), 16U);
    const auto& graph = ctx->graph.raw();
    LAPILLI_CHECK_EQ(graph.edges.size(), 8U);
    LAPILLI_CHECK_EQ(graph.reference_evidence.value().size(), 2U);
    LAPILLI_CHECK_EQ(graph.unresolved.value().at(0).reason, UnresolvedReason::AbstractNoImpl);
    const auto& registry = graph.type_registry.value();
    const std::vector<std::string> known{"Cashier", "Sale", "Rate"};
    LAPILLI_CHECK_EQ(registry.known.values(), known);
    const auto total = registry.methods.get_copy("Cashier").value().get_copy("Total").value().at(0);
    LAPILLI_CHECK(std::holds_alternative<std::nullptr_t>(total.return_type));
    LAPILLI_CHECK_EQ(ctx->functions.front().id.value(), total.id);
    LAPILLI_CHECK(std::holds_alternative<std::monostate>(ctx->functions.front().return_type));
    LAPILLI_CHECK(registry.free_returns.get_copy("checkout").value().has("checkout()"));
    const auto& checkout = ctx->functions.at(4);
    LAPILLI_CHECK_EQ(checkout.name, "checkout");
    LAPILLI_CHECK_EQ(graph.adjacency.get_copy(*checkout.id).value().size(), 1U);
    LAPILLI_CHECK_EQ(graph.reverse_adjacency.get_copy(*checkout.id).value().size(), 2U);
    const auto& matches = checkout.template_matches.value();
    LAPILLI_CHECK_EQ(matches.size(), 1U);
    const auto key = matches.begin()->first;
    LAPILLI_CHECK(key.contains('\0'));
    LAPILLI_CHECK(!matches.get_copy(key).value());
    LAPILLI_CHECK_EQ(ctx->functions.at(11).template_matches.value().get_copy(key).value().value(),
                     "$PRICE=value");
    const auto& domain = ctx->domains.value().at(0);
    LAPILLI_CHECK_EQ(domain.description.value(), "商品の代金を計算する");
    LAPILLI_CHECK_EQ(domain.violations.size(), 2U);
    LAPILLI_CHECK_EQ(domain.implementors, graph.nodes.keys());
    const auto& rule = ctx->rules.value().at(0);
    LAPILLI_CHECK_EQ(rule.id, domain.violations.front().rule_id);
    const auto& forbidden = std::get<Predicate::EdgeForbidden>(rule.predicate.value);
    LAPILLI_CHECK_EQ(forbidden.from.name_pattern.value(), "^checkout$");
    LAPILLI_CHECK_EQ(ctx->links.value().at(0).from.value, checkout.source_range.file_path);
    LAPILLI_CHECK_EQ(ctx->spec_clauses.value().at(0).heading, "会計");
}

constexpr char kRecoveryTest[] =
    "recovery retains all empty adjacency buckets and recovered functions";
LAPILLI_TEST(kRecoveryTest) {
    const auto ctx = load_context("recovery.json");
    LAPILLI_CHECK(ctx.has_value());
    check_snapshot(*ctx, original("recovery.json"));
    LAPILLI_CHECK_EQ(ctx->files.size(), 20U);
    LAPILLI_CHECK_EQ(ctx->functions.size(), 14U);
    const auto& graph = ctx->graph.raw();
    LAPILLI_CHECK(graph.edges.empty());
    LAPILLI_CHECK_EQ(graph.adjacency.size(), 14U);
    LAPILLI_CHECK_EQ(graph.reverse_adjacency.size(), 14U);
    LAPILLI_CHECK_EQ(graph.unresolved.value().at(0).reason, UnresolvedReason::NoLocalCandidate);
    LAPILLI_CHECK(!ctx->functions.front().template_matches);
    LAPILLI_CHECK(ctx->rules && ctx->rules->empty());
}

constexpr char kInvalidTest[] =
    "missing file, malformed JSON and invalid context structures report distinct errors";
LAPILLI_TEST(kInvalidTest) {
    LAPILLI_CHECK_EQ(load_context("missing.json").error(), ContextError::Read);
    LAPILLI_CHECK_EQ(parse_context("{").error(), ContextError::InvalidJson);
    auto input = original("market.json");
    auto& nodes = input.at("graph").at("nodes");
    nodes.at(1) = nodes.at(0);
    LAPILLI_CHECK_EQ(parse_context(input.dump()).error(), ContextError::InvalidContext);
    input = original("recovery.json");
    input.at("files").at(0).at("referenceSyntax").at("version") = 1;
    LAPILLI_CHECK_EQ(parse_context(input.dump()).error(), ContextError::InvalidContext);
    input = original("market.json");
    input.at("functions").at(0).at("sourceRange").at("start").at("column") = -1;
    LAPILLI_CHECK_EQ(parse_context(input.dump()).error(), ContextError::InvalidContext);
}

} // namespace anatomia::tests::context
