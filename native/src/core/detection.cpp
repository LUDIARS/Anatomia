// @spec 増分の仕組み（2 段）
#include "cache/store.hpp"
#include "common/environment.hpp"
#include "core/analysis_phases.hpp"
#include "core/records.hpp"
#include "domains/core/cache.hpp"
#include "domains/core/compile.hpp"

namespace anatomia::core::detail {
Expected<domains::DomainOntology, domains::DomainDiagnostic> ontology_for(
    std::string_view root, const AnalyzeOptions& options) {
    domains::LoadOntologyOptions settings;
    settings.builtins = options.builtins;
    if (!options.plugin_dir &&
        anatomia::read_environment_variable("ANATOMIA_PLUGIN_DIR").value_or("").empty()) {
        const auto committed = domains::resolve_committed_ontology_dir(root);
        if (!committed) return Unexpected{committed.error()};
        if (*committed) {
            settings.skip_invalid = true;
            return domains::load_ontology(**committed, settings);
        }
    }
    return domains::load_ontology(options.plugin_dir, settings);
}

namespace {
using Results = std::vector<DetectionResult>;
Expected<Results, AnalysisError> detected(const AnalysisContext& context,
                                          const domains::DomainOntology& ontology,
                                          cache::ICacheStore* store) {
    std::string key;
    if (store) {
        auto identity = domains::detection_cache_key(context.files, ontology, context.repo_path);
        if (!identity)
            return Unexpected{AnalysisError{std::string{domains::to_string(identity.error())}}};
        key = std::move(*identity);
        if (auto raw = store->get(key)) {
            if (auto hit = records::detections(*raw)) return std::move(*hit);
        }
    }
    auto result =
        domains::detect_domains(ontology, context.graph, context.functions, {context.repo_path});
    if (!result) return Unexpected{AnalysisError{result.error().message}};
    if (store) {
        const auto saved = store->set(key, records::encode(*result));
        if (!saved) return Unexpected{AnalysisError{saved.error()}};
    }
    return std::move(*result);
}
} // namespace

Expected<std::monostate, AnalysisError> detect(AnalysisContext& context,
                                               const AnalyzeOptions& options,
                                               const domains::DomainOntology& ontology) {
    auto all = detected(context, ontology, options.detection_cache.get());
    if (!all) return Unexpected{all.error()};
    auto partition = domains::partition_detection_results(*all);
    context.domains = std::move(partition.domains);
    context.policy_results = std::move(partition.policy_results);
    auto rules = domains::compile_domain_rules(ontology);
    if (!rules) return Unexpected{AnalysisError{rules.error().message}};
    context.rules = std::move(*rules);
    return std::monostate{};
}
} // namespace anatomia::core::detail
