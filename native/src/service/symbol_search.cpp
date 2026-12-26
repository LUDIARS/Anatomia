// Domain: delivery-surface
// @spec code.symbol.search
#include "service/symbol_search.hpp"

#include "fs/repo_path.hpp"
#include "service/analysis_step.hpp"
#include "service/budget.hpp"
#include "service/symbol_text.hpp"

#include <algorithm>
#include <chrono>
#include <functional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace anatomia::service {
namespace {
using portus::Json;

constexpr std::size_t kMostNameLength = 256;

struct Query {
    std::string project;
    std::vector<std::string> terms;
    std::size_t limit = 20;
    bool allow_stale = false;
};

struct Hit {
    const CodeNode* node = nullptr;
    std::string path;
    std::size_t terms = 0;
};

struct Found {
    std::vector<std::size_t> matches;
    // Those with more of the terms first, then by name and id.
    std::vector<Hit> hits;
};

Found find(const core::AnalysisContext& context, const std::vector<std::string>& wanted) {
    const Terms terms(wanted);
    Found out{.matches = std::vector<std::size_t>(wanted.size()), .hits = {}};
    for (const auto& [id, node] : context.graph.raw().nodes) {
        auto path = fs::to_repo_relative(node.source_range.file_path, context.repo_path);
        const auto found = terms.in(node.name, path);
        if (found.empty()) continue;
        for (const auto term : found) ++out.matches[term];
        out.hits.push_back({.node = &node, .path = std::move(path), .terms = found.size()});
    }
    std::ranges::sort(out.hits, [](const Hit& a, const Hit& b) {
        return std::tie(b.terms, a.node->name, a.node->id.value) <
               std::tie(a.terms, b.node->name, b.node->id.value);
    });
    return out;
}

Json render(const Found& found, const Query& query, std::size_t& shown) {
    Json counts = Json::array();
    for (std::size_t i = 0; i < query.terms.size(); ++i)
        counts.push_back(Json::object({{"term", query.terms[i]}, {"matches", found.matches[i]}}));
    Json hits = Json::array();
    Budget budget;
    for (const auto& hit : found.hits) {
        const auto& node = *hit.node;
        auto row = Json::object({{"id", node.id.value},
                                 {"name", cut(node.name, kMostNameLength)},
                                 {"kind", kind_name(node.kind)},
                                 {"path", hit.path},
                                 {"startLine", node.source_range.start.line + 1}});
        if (shown == query.limit || !budget.take(row)) break;
        hits.push_back(std::move(row));
        ++shown;
    }
    return Json::object({{"counts", std::move(counts)}, {"hits", std::move(hits)}});
}

void search(Job& job, project::AnalysisDesk& desk, const Query& query) {
    const auto analysis = job.add(job.root(), {.name = "analysis"});
    const auto unit = job.add(job.root(), {.name = "search", .after = analysis});
    Analysis analyzed;
    bool stale = false;
    if (query.allow_stale) {
        if (!job.start(analysis)) return;
        const auto kept = desk.latest(query.project);
        if (!kept) return job.fail(analysis, "not-analyzed", false);
        analyzed = kept->analysis;
        stale = kept->stale;
        job.succeed(analysis, summarize(*analyzed, true));
    } else {
        analyzed = analyze(job, desk, query.project, analysis);
    }
    if (!analyzed || !job.start(unit)) return;
    const auto& graph = analyzed->context->graph.raw();
    std::size_t shown = 0;
    job.succeed(unit, render(find(*analyzed->context, query.terms), query, shown));
    job.finish(Json::object({{"sourceRevision", revision_of(*analyzed)},
                             {"stale", stale},
                             {"nodes", graph.nodes.size()},
                             {"edges", graph.edges.size()},
                             {"hits", shown}}));
}
} // namespace

Offer offer_symbol_search(project::AnalysisDesk& desk) {
    return {.number = OperationNumber::CodeSymbolSearch,
            .name = "code-symbol-search",
            .retain = std::chrono::minutes(10),
            .units = 3,
            .depth = 2,
            .per_project = 8,
            .callers = {"concordia"},
            .prepare = [&desk](Arguments& arguments) {
                Query query;
                query.project = arguments.project();
                query.terms = arguments.texts("terms", 16, {.least = 1, .most = 64});
                query.limit = static_cast<std::size_t>(arguments.integer("limit", 1, 100, 20));
                query.allow_stale = arguments.flag("allowStale", false);
                arguments.require(!query.terms.empty(), "terms is required");
                return Prepared{.project = query.project,
                                .body = [&desk, query](Job& job) { search(job, desk, query); }};
            }};
}

} // namespace anatomia::service
