// @spec verify — 5 ゲート検証パイプライン
#include "core/verdict.hpp"

#include "cache/embedding.hpp"
#include "cache/store.hpp"
#include "core/analyze.hpp"
#include "core/diff_source.hpp"
#include "dag/extract.hpp"
#include "dag/merkle.hpp"
#include "dag/normalize.hpp"
#include "dag/parser.hpp"
#include "domains/core/card.hpp"
#include "domains/core/provider.hpp"
#include "fs/source_extensions.hpp"
#include "graph/build.hpp"
#include "graph/in_memory.hpp"
#include "project/paths.hpp"
#include "supply/gates/findings.hpp"
#include "supply/gates/plan_conformance.hpp"
#include "supply/verify.hpp"
#include "supply/verify_inputs.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <span>
#include <utility>
#include <vector>

namespace anatomia::core {
namespace {
using supply::SupplyError;
using supply::SupplyFailure;
using supply::SupplyResult;
constexpr std::array kGates{GateResult::Gate::RuleConformance, GateResult::Gate::Duplication,
                            GateResult::Gate::SpecLinkage, GateResult::Gate::CouplingDelta,
                            GateResult::Gate::ConventionDrift};
using CardTexts = std::vector<supply::DiffInput::DomainCardText>;

Unexpected<SupplyFailure> failure(SupplyError code, std::string_view message) {
    return Unexpected{SupplyFailure{code, std::string{message}}};
}

// One store for every verify of the process, so that unchanged card texts embed once.
std::shared_ptr<cache::ICacheStore> shared_embedding_cache() {
    static cache::EmbeddingContext context;
    return context.shared_embedding_cache();
}

providers::EmbeddingClient cached_embedder(const providers::Providers& providers,
                                           std::shared_ptr<cache::ICacheStore> store) {
    auto inner =
        [embed = providers.embed](
            std::span<const std::string> texts) -> Expected<cache::Embeddings, std::string> {
        auto vectors = embed(texts);
        if (!vectors) return Unexpected{vectors.error().message};
        return std::move(*vectors);
    };
    auto cached = cache::create_cached_embedder(std::move(inner),
                                                store ? std::move(store) : shared_embedding_cache(),
                                                providers.embed_model_id);
    return [embed = std::move(cached)](
               std::span<const std::string> texts) -> providers::ProviderResult<cache::Embeddings> {
        auto vectors = embed(texts);
        if (!vectors)
            return Unexpected{
                providers::ProviderFailure{providers::ProviderError::Embedding, vectors.error()}};
        return std::move(*vectors);
    };
}

// The compare text of each domain that has code. The card store spares the model a repetition.
SupplyResult<CardTexts> domain_card_texts(const AnalysisContext& ctx, const VerifyOptions& opts) {
    CardTexts texts;
    if (!ctx.domains) return texts;
    const auto llm = domains::adapt_completion_client(opts.providers->llm, {});
    for (const auto& domain : *ctx.domains) {
        if (domain.implementors.empty()) continue;
        const auto card =
            domains::generate_card(domain.domain, domain, ctx.graph, llm, opts.card_cache,
                                   {.model_id = opts.providers->llm_model_id});
        if (!card) return failure(SupplyError::Provider, card.error().message);
        std::vector<std::string> lines{card->summary};
        lines.insert(lines.end(), card->rules.begin(), card->rules.end());
        texts.push_back({card->domain, supply::detail::join(lines, "\n")});
    }
    return texts;
}

// The analyzed graph with the changed functions and their calls laid over it. The unmodified
// graph would hide a brand-new call into a forbidden layer.
struct DiffGraph {
    std::vector<FunctionNode> functions;
    graph::InMemoryCodeGraph graph;
};

Expected<dag::Tree, dag::DagDiagnostic> parse_diff(std::string_view diff,
                                                   const std::optional<std::string>& path) {
    const auto named = path && !path->empty() ? path : detail::diff_target_path(diff);
    const auto lang = named && !named->empty() ? lang_for(*named) : Lang::Cpp;
    return dag::parse(lapilli::text::to_utf16(detail::source_from_diff(diff)), lang);
}

// The verdict of a file whose functions could not be read. Source code fails, because no gate
// looked at it. A data file holds no functions to look at.
Verdict too_deep_verdict(std::string_view reason, const std::optional<std::string>& path) {
    const auto data = path && !fs::analyzed_source_exts().has(project::extension(*path));
    Verdict verdict{.pass = data, .gates = {}, .anchors = {}, .suggestion = std::nullopt};
    for (const auto gate : kGates)
        verdict.gates.push_back(
            {.gate = gate, .pass = true, .anchors = {}, .suggestion = std::nullopt});
    if (data) return verdict;
    const auto text =
        path.value_or("<diff>") + ": not checked, " + std::string{reason} + ". Reduce the nesting.";
    auto& conformance = verdict.gates.front();
    conformance.pass = false;
    conformance.suggestion = text;
    verdict.suggestion = "[BLOCK rule_conformance] " + text;
    return verdict;
}

SupplyResult<DiffGraph> overlay(const AnalysisContext& ctx, const dag::Tree& tree,
                                const std::string& file_path) {
    auto functions = dag::extract_functions(tree, file_path);
    for (auto& function : functions) {
        if (!function.body_ast) return failure(SupplyError::Input, function.name);
        const auto id = dag::assign_anchor_id(function, dag::normalize(*function.body_ast));
        if (!id) return failure(SupplyError::Input, id.error().message);
    }
    const auto file =
        dag::build_file_node(file_path, functions, dag::extract_type_decls(tree, file_path));
    if (!file) return failure(SupplyError::Input, file.error().message);
    const std::span files{&*file, 1};
    auto graph = graph::augment_graph(ctx.graph.raw(), files, graph::extract_edge_info(files));
    if (!graph) return failure(SupplyError::Graph, graph::to_string(graph.error()));
    return DiffGraph{std::move(functions), graph::InMemoryCodeGraph{std::move(*graph)}};
}

// What every section of a diff shares: cutoffs, cards and the embedder.
struct Resources {
    supply::Thresholds thresholds;
    std::optional<CardTexts> cards;
    providers::EmbeddingClient embed;
};

SupplyResult<Resources> resources_for(const AnalysisContext& ctx, const VerifyOptions& opts) {
    auto thresholds = supply::verify_thresholds(ctx);
    if (!thresholds) return Unexpected{thresholds.error()};
    if (!opts.providers) {
        // Without cards the duplication gate has nothing to compare and never embeds.
        return Resources{*thresholds, std::nullopt, {}};
    }
    auto cards = domain_card_texts(ctx, opts);
    if (!cards) return Unexpected{cards.error()};
    return Resources{*thresholds, std::move(*cards),
                     cached_embedder(*opts.providers, opts.embedding_cache)};
}

SupplyResult<Verdict> section_verdict(const AnalysisContext& ctx, std::string_view diff,
                                      std::optional<std::string> path, const Resources& shared) {
    // Without the diff's own header, no link, rule or sibling would ever match the functions.
    if (!path) path = detail::diff_target_path(diff);
    const auto tree = parse_diff(diff, path);
    if (!tree && tree.error().code == dag::DagError::SyntaxTooDeep)
        return too_deep_verdict(tree.error().message, path);
    if (!tree) return failure(SupplyError::Input, tree.error().message);
    auto overlaid = overlay(ctx, *tree, path.value_or("<diff>"));
    if (!overlaid) return Unexpected{overlaid.error()};
    auto siblings = supply::select_siblings(ctx, path, overlaid->functions);
    const supply::DiffInput input{.changed = std::move(overlaid->functions),
                                  .graph = overlaid->graph,
                                  .base_graph = &ctx.graph,
                                  .rules = ctx.rules,
                                  .membership = std::nullopt,
                                  .domain_cards = shared.cards,
                                  .spec_clauses = std::nullopt,
                                  .links = ctx.links,
                                  .thresholds = shared.thresholds,
                                  .siblings = std::move(siblings)};
    const auto gates =
        supply::build_default_gates({.embed = shared.embed, .similarity_threshold = std::nullopt});
    return supply::verify(input, gates);
}

std::optional<std::string> merged_text(std::vector<std::string> suggestions) {
    if (suggestions.empty()) return std::nullopt;
    return supply::detail::join(supply::detail::unique_strings(std::move(suggestions)), "\n");
}

Verdict merge_verdicts(const std::vector<Verdict>& verdicts) {
    Verdict merged{.pass = true, .gates = {}, .anchors = {}, .suggestion = std::nullopt};
    for (const auto name : kGates) {
        GateResult result{.gate = name, .pass = true, .anchors = {}, .suggestion = std::nullopt};
        std::vector<std::string> suggestions;
        for (const auto& verdict : verdicts) {
            for (const auto& gate : verdict.gates) {
                if (gate.gate != name) continue;
                result.pass = result.pass && gate.pass;
                result.anchors.insert(result.anchors.end(), gate.anchors.begin(),
                                      gate.anchors.end());
                if (gate.suggestion) suggestions.push_back(*gate.suggestion);
            }
        }
        result.anchors = supply::detail::unique_anchors(std::move(result.anchors));
        result.suggestion = merged_text(std::move(suggestions));
        merged.gates.push_back(std::move(result));
    }
    std::vector<std::string> suggestions;
    for (const auto& verdict : verdicts) {
        merged.pass = merged.pass && verdict.pass;
        merged.anchors.insert(merged.anchors.end(), verdict.anchors.begin(), verdict.anchors.end());
        if (verdict.suggestion) suggestions.push_back(*verdict.suggestion);
    }
    merged.anchors = supply::detail::unique_anchors(std::move(merged.anchors));
    merged.suggestion = merged_text(std::move(suggestions));
    return merged;
}

SupplyResult<Verdict> gate_verdict(const AnalysisContext& ctx, std::string_view diff,
                                   std::optional<std::string_view> target_path,
                                   const VerifyOptions& opts) {
    const auto shared = resources_for(ctx, opts);
    if (!shared) return Unexpected{shared.error()};
    const auto sections = target_path && !target_path->empty() ? std::vector<detail::DiffSection>{}
                                                               : detail::split_diff_by_file(diff);
    if (sections.empty()) {
        std::optional<std::string> path;
        if (target_path) path = std::string{*target_path};
        return section_verdict(ctx, diff, std::move(path), *shared);
    }
    std::vector<Verdict> verdicts;
    for (const auto& section : sections) {
        auto verdict = section_verdict(ctx, section.diff, section.path, *shared);
        if (!verdict) return Unexpected{verdict.error()};
        verdicts.push_back(std::move(*verdict));
    }
    return merge_verdicts(verdicts);
}
} // namespace

SupplyResult<Verdict> build_verdict(const AnalysisContext& ctx, std::string_view diff,
                                    std::optional<std::string_view> target_path,
                                    const VerifyOptions& opts) {
    auto verdict = gate_verdict(ctx, diff, target_path, opts);
    if (!verdict || !opts.plan) return verdict;
    // A file is off the plan only after every plan item was considered, so this gate sees the
    // whole diff once instead of each file.
    supply::PlanConformanceOptions options;
    if (opts.plan_repo && !opts.plan_repo->empty()) options.repo = opts.plan_repo;
    auto gate = supply::plan_conformance_gate(*opts.plan, detail::diff_target_paths(diff), options);
    if (!gate) return Unexpected{gate.error()};
    if (gate->suggestion && !gate->suggestion->empty()) {
        auto text = verdict->suggestion.value_or("");
        if (!text.empty()) text += "\n\n";
        verdict->suggestion = text + "[warn plan_conformance] " + *gate->suggestion;
    }
    verdict->gates.push_back(std::move(*gate));
    return verdict;
}
} // namespace anatomia::core
