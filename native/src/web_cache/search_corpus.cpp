#include "web_cache/search_corpus.hpp"

#include "core/analyze.hpp"
#include "frameworks/scan_text.hpp"

#include <lapilli/text.hpp>

#include <unordered_map>
#include <utility>

namespace anatomia::web_cache {
namespace {
// Free text of an entry in UTF-16 units.
constexpr long long kTextCap = 400;

void add_functions(Json& entries, const core::AnalysisContext& ctx,
                   const modules::ModuleIndex& index) {
    std::unordered_map<std::string_view, std::vector<std::string>> owners;
    if (ctx.domains)
        for (const auto& domain : *ctx.domains)
            for (const auto& anchor : domain.implementors)
                owners[anchor.value].push_back(domain.domain);
    std::unordered_map<std::string_view, std::string_view> signatures;
    for (const auto& fn : ctx.functions)
        if (fn.id && !fn.id->value.empty())
            signatures.insert_or_assign(fn.id->value, fn.signature);
    for (const auto& [id, node] : ctx.graph.raw().nodes) {
        if (node.kind != NodeKind::Function && node.kind != NodeKind::Method) continue;
        Json row = {{"kind", "function"},
                    {"ref", node.id.value},
                    {"title", node.name},
                    {"file", frameworks::scan::relative(ctx.repo_path, node.source_range.file_path)},
                    {"line", node.source_range.start.line}};
        if (const auto found = owners.find(node.id.value); found != owners.end())
            row["domains"] = found->second;
        if (const auto* module = index.get(node.id)) row["module"] = *module;
        if (const auto found = signatures.find(node.id.value); found != signatures.end())
            row["text"] = lapilli::text::js_slice(found->second, 0, kTextCap);
        entries.push_back(std::move(row));
    }
}

void add_domains(Json& entries, const core::AnalysisContext& ctx) {
    if (!ctx.domains) return;
    for (const auto& domain : *ctx.domains) {
        if (domain.implementors.empty()) continue;
        entries.push_back(
            {{"kind", "domain"},
             {"ref", domain.domain},
             {"title", domain.domain},
             {"domains", Json::array({domain.domain})},
             {"text", std::to_string(domain.implementors.size()) + " functions; " +
                          (domain.conforms ? "conforms"
                                           : std::to_string(domain.violations.size()) +
                                                 " violations")}});
    }
}
} // namespace

Json build_search_corpus(const core::AnalysisContext& ctx,
                         const modules::ModuleEvaluation& evaluation,
                         const modules::ModuleIndex& index) {
    auto entries = Json::array();
    add_functions(entries, ctx, index);
    add_domains(entries, ctx);
    for (const auto& module : evaluation.modules)
        entries.push_back({{"kind", "module"},
                           {"ref", module.id},
                           {"title", module.label},
                           {"module", module.id},
                           {"text", std::to_string(module.anchors.size()) + " functions in " +
                                        std::to_string(module.files.size()) + " files"}});
    if (ctx.spec_clauses)
        for (const auto& clause : *ctx.spec_clauses)
            entries.push_back({{"kind", "spec"},
                               {"ref", clause.id},
                               {"title", clause.heading},
                               {"file", clause.source_file},
                               {"text", lapilli::text::js_slice(clause.text, 0, kTextCap)}});
    return {{"entries", std::move(entries)}};
}

} // namespace anatomia::web_cache
