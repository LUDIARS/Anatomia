// @spec 振る舞い（入力 → 処理 → 出力）
#include "cache/embedding.hpp"
#include "contracts/checks.hpp"
#include "contracts/runtime.hpp"
#include "core/analysis_phases.hpp"
#include "fs/walk.hpp"
#include "graph/cache.hpp"
#include "obs/vestigium.hpp"
#include "project/detect_profile.hpp"
#include "project/paths.hpp"

#include <lapilli/text.hpp>

#include <chrono>
#include <iostream>
#include <utility>

namespace anatomia::core {
namespace {
void phase_error(const AnalysisContext& context, bool quiet, std::string_view phase,
                 std::string_view reason) {
    const std::string label = std::string{phase} + " failed";
    // String(error) starts with the name of the error.
    const std::string message = "Error: " + std::string{reason};
    obs::vg_write("error", "anatomia " + label,
                  {{"repo", project::path::basename(context.repo_path)},
                   {"files", context.files.size()},
                   {"error", lapilli::text::js_slice(message, 0, 500)}});
    if (!quiet) std::cerr << "[anatomia/analyze] " << label << ": " << message << '\n';
}

// Node returns completed empty arrays even for a deliberately disabled stage.
AnalysisContext initial_context(std::string_view root, project::ProjectProfile profile,
                                const std::optional<AnalysisScope>& scope) {
    AnalysisContext context;
    context.repo_path = root;
    context.project_profile = profile;
    context.domains.emplace();
    context.policy_results.emplace();
    context.rules.emplace();
    context.spec_clauses.emplace();
    context.links.emplace();
    context.skipped.emplace();
    context.semantic_linked = false;
    if (is_partial_scope(scope)) {
        auto& partial = context.partial.emplace();
        if (scope->paths && !scope->paths->empty()) partial.paths = scope->paths;
        if (scope->domains == false) partial.domains = false;
        if (scope->spec == false) partial.spec = false;
    }
    return context;
}
// A rejected analysis is an exception for the shared wrapper, so that it records no verdict.
struct Rejected {
    AnalysisError error;
};

Expected<AnalysisContext, AnalysisError> run_phases(std::string_view root,
                                                    const AnalyzeOptions& options,
                                                    cache::EmbeddingContext& embeddings) {
    const auto start = std::chrono::steady_clock::now();
    const auto name = project::path::basename(root);
    obs::vg_write("info", "anatomia analyze start",
                  {{"repo", name},
                   {"quiet", options.quiet},
                   {"prior_files", options.prior_files ? options.prior_files->size() : 0}});
    const auto paths =
        fs::collect_project_files(root, fs::profile_source_exts(), detail::warn_walk);
    const auto profile = project::build_project_profile(root, paths);
    if (!profile) return Unexpected{AnalysisError{profile.error()}};
    auto context = initial_context(root, *profile, options.scope);
    std::optional<domains::DomainOntology> ontology;
    std::optional<domains::DomainDiagnostic> failure;
    if (!context.partial || context.partial->domains != false) {
        auto loaded = detail::ontology_for(root, options);
        if (loaded)
            ontology = std::move(*loaded);
        else
            failure = loaded.error();
    }
    auto collected =
        detail::collect_sources(context, options, paths, ontology ? &*ontology : nullptr, failure);
    if (!collected) return Unexpected{collected.error()};

    auto graph = graph::cached_graph(context.files, root, options.graph_cache.get());
    if (!graph)
        return Unexpected{AnalysisError{"graph: " + std::string{graph::to_string(graph.error())}}};
    context.graph = std::move(*graph);
    if (failure)
        phase_error(context, options.quiet, "domain detection", failure->message);
    else if (ontology) {
        const auto result = detail::detect(context, options, *ontology);
        if (!result)
            phase_error(context, options.quiet, "domain detection", result.error().message);
    }
    if (!context.partial || context.partial->spec != false) {
        const auto result = detail::link_specs(context, options, embeddings);
        if (!result) phase_error(context, options.quiet, "spec linking", result.error().message);
    }
    const auto elapsed = std::chrono::steady_clock::now() - start;
    obs::vg_write(
        "info", "anatomia analyze done",
        {{"repo", name},
         {"files", context.files.size()},
         {"functions", context.functions.size()},
         {"skipped", context.skipped->size()},
         {"domains", context.domains->size()},
         {"policies", context.policy_results->size()},
         {"links", context.links->size()},
         {"duration_ms", std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count()}});
    return context;
}
} // namespace

void detail::warn_walk(std::string_view message) { std::cerr << message << '\n'; }

bool is_partial_scope(const std::optional<AnalysisScope>& scope) noexcept {
    return scope && ((scope->paths && !scope->paths->empty()) || scope->domains == false ||
                     scope->spec == false);
}

Lang lang_for(std::string_view file_path) {
    const auto ext = project::extension(file_path);
    if (ext == ".cs") return Lang::CSharp;
    if (ext == ".tsx" || ext == ".jsx") return Lang::Tsx;
    if (fs::ts_family_exts().has(ext)) return Lang::TypeScript;
    return Lang::Cpp;
}

std::vector<AnchorId> get_impact_radius(const AnalysisContext& context, const AnchorId& anchor) {
    std::vector<AnchorId> ids;
    for (auto& node : context.graph.reachable(anchor)) ids.push_back(std::move(node.id));
    return ids;
}

Expected<AnalysisContext, AnalysisError> analyze_in_context(std::string_view root,
                                                            const AnalyzeOptions& options,
                                                            cache::EmbeddingContext& embeddings) {
    contracts::ContractLog log;
    try {
        return contracts::contract(
            log, {.contract_id = "C-4", .id = "836d3589", .where = "src/core.ts:396"},
            [&]() -> AnalysisContext {
                auto context = run_phases(root, options, embeddings);
                if (!context) throw Rejected{std::move(context.error())};
                return std::move(*context);
            },
            [](const AnalysisContext& context) {
                return contracts::cpp_header_analysis(context.files, [&](const AnchorId& id) {
                    return context.graph.raw().nodes.has(id);
                });
            });
    } catch (Rejected& rejected) {
        return Unexpected{std::move(rejected.error)};
    }
}

Expected<AnalysisContext, AnalysisError> analyze(std::string_view root,
                                                 const AnalyzeOptions& options) {
    cache::EmbeddingContext embeddings;
    return analyze_in_context(root, options, embeddings);
}
} // namespace anatomia::core
