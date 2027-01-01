// Domain: delivery-surface
// @spec domain.map.read
#include "service/domain_map.hpp"

#include "knowledge/base/write_root.hpp"
#include "knowledge/code_symbol.hpp"
#include "knowledge/log.hpp"
#include "service/analysis_step.hpp"
#include "service/budget.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>
#include <filesystem>
#include <map>
#include <set>
#include <string_view>
#include <utility>

namespace anatomia::service {
namespace {
using knowledge::KnowledgeGraph;
using knowledge::KnowledgeNodeKind;
using portus::Json;

constexpr std::size_t kMostNameLength = 256;
constexpr std::size_t kMostPurposeLength = 400;
constexpr std::size_t kMostLogBytes = std::size_t{512} * 1024 * 1024;

std::string text_of(const knowledge::KnowledgeNode& node, const char* key,
                    std::string_view fallback) {
    if (node.data && node.data->is_object()) {
        const auto found = node.data->find(key);
        if (found != node.data->end() && found->is_string()) return found->get<std::string>();
    }
    return std::string(fallback);
}

struct Declarations {
    KnowledgeGraph state;
    // The kind of the failure, or empty.
    std::string failure;
};

// The approved records of the project. A project without a log has none yet.
Declarations read_declarations(const project::Project& project) {
    std::error_code error;
    if (!std::filesystem::is_directory(lapilli::fs::from_utf8(project.root_path), error))
        return {.state = {}, .failure = "source-unreadable"};
    const auto root = knowledge::resolve_knowledge_write_root(
        {.root_path = project.root_path,
         .knowledge_write_root = project.knowledge_write_root,
         .spec_dirs = project.spec_dirs});
    if (!root) {
        // Without a place for records nobody can have approved one.
        if (root.error().code == knowledge::WriteRootError::Unavailable) return {};
        return {.state = {}, .failure = "declaration-invalid"};
    }
    const auto log = lapilli::fs::from_utf8(*root) / "data" / "domain-map" /
                     lapilli::fs::from_utf8(project.id + ".knowledge.jsonl");
    if (!std::filesystem::exists(log, error) && !error) return {};
    std::string text;
    try {
        text = lapilli::fs::read_file_or_throw(log, kMostLogBytes);
    } catch (const std::exception&) {
        return {.state = {}, .failure = "source-unreadable"};
    }
    auto state = knowledge::replay_knowledge_log(text);
    if (!state) return {.state = {}, .failure = "declaration-invalid"};
    return {.state = std::move(*state), .failure = {}};
}

Json or_null(const std::optional<std::string>& text) { return text ? Json(*text) : Json(); }

Json render(const DomainPage& page, const std::optional<std::string>& head) {
    Json rows = Json::array();
    for (const auto& domain : page.domains)
        rows.push_back(
            Json::object({{"id", domain.id}, {"name", domain.name}, {"purpose", domain.purpose}}));
    return Json::object({{"knowledgeHead", or_null(head)},
                         {"domains", std::move(rows)},
                         {"next", or_null(page.next)}});
}

// Every symbol of the analysis under the name that the records use.
std::set<std::string> present_symbols(const project::Project& project,
                                      const project::DeskAnalysis& analysis) {
    std::set<std::string> out;
    const auto revision = revision_of(analysis);
    for (const auto& [id, node] : analysis.context->graph.raw().nodes) {
        const auto symbol =
            knowledge::describe_code_symbol(project.id, project.root_path,
                                            {.id = node.id,
                                             .name = node.name,
                                             .signature = std::nullopt,
                                             .signature_shape = node.signature_shape,
                                             .source_range = node.source_range},
                                            revision);
        if (symbol) out.insert(symbol->symbol_id);
    }
    return out;
}

Json render_status(const DomainPage& page, const std::set<std::string>& present) {
    Json rows = Json::array();
    for (const auto& domain : page.domains) {
        const auto count = std::ranges::count_if(
            domain.owned_code_symbol_ids,
            [&present](const std::string& symbol) { return present.contains(symbol); });
        rows.push_back(
            Json::object({{"id", domain.id},
                          {"name", domain.name},
                          {"implementationStatus",
                           domain.owned_code_symbol_ids.empty() ? "missing" : "implemented"},
                          {"implementors", count}}));
    }
    return Json::object({{"domains", std::move(rows)}, {"next", or_null(page.next)}});
}

struct Query {
    std::string project;
    std::size_t limit = 200;
    std::optional<std::string> after;
};

void read(Job& job, project::AnalysisDesk& desk, const Query& query) {
    const auto declarations = job.add(job.root(), {.name = "declarations"});
    const auto analysis = job.add(job.root(), {.name = "analysis", .after = declarations});
    const auto domains = job.add(job.root(), {.name = "domains", .after = analysis});

    if (!job.start(declarations)) return;
    const auto project = desk.find(query.project);
    auto records = project ? read_declarations(*project)
                           : Declarations{.state = {}, .failure = "source-unreadable"};
    if (!records.failure.empty()) return job.fail(declarations, records.failure, false);
    const auto page = read_domain_page(records.state, query.after, query.limit);
    if (!page) return job.fail(declarations, "cursor-invalid", false);
    const auto head = records.state.head;
    job.succeed(declarations, render(*page, head));

    const auto analyzed = analyze(job, desk, query.project, analysis);
    if (!analyzed || !job.start(domains)) return;
    job.succeed(domains, render_status(*page, present_symbols(*project, *analyzed)));
    job.finish(Json::object({{"knowledgeHead", or_null(head)},
                             {"sourceRevision", revision_of(*analyzed)},
                             {"total", page->total},
                             {"next", or_null(page->next)}}));
}
} // namespace

std::optional<DomainPage> read_domain_page(const KnowledgeGraph& state,
                                           const std::optional<std::string>& after,
                                           std::size_t limit) {
    std::map<std::string_view, const knowledge::KnowledgeNode*> sorted;
    for (const auto& [id, node] : state.nodes)
        if (node.kind == KnowledgeNodeKind::Domain) sorted.emplace(node.id, &node);
    auto at = sorted.begin();
    if (after) {
        at = sorted.find(*after);
        if (at == sorted.end()) return std::nullopt;
        ++at;
    }
    DomainPage out;
    out.total = sorted.size();
    Budget budget;
    for (; at != sorted.end() && out.domains.size() < limit; ++at) {
        const auto& node = *at->second;
        DomainPage::Domain domain{.id = node.id,
                                  .name = cut(text_of(node, "name", node.id), kMostNameLength),
                                  .purpose = cut(text_of(node, "purpose", ""), kMostPurposeLength),
                                  .owned_code_symbol_ids = {}};
        // Both units of the operation carry the page. The later rows are the wider ones by count.
        if (!budget.take(Json::object({{"id", domain.id},
                                       {"name", domain.name},
                                       {"purpose", domain.purpose},
                                       {"implementors", 0}})))
            break;
        out.domains.push_back(std::move(domain));
    }
    if (at != sorted.end() && !out.domains.empty()) out.next = out.domains.back().id;

    std::map<std::string_view, DomainPage::Domain*> shown;
    for (auto& domain : out.domains) shown.emplace(domain.id, &domain);
    for (const auto& [id, edge] : state.edges) {
        if (edge.kind != knowledge::KnowledgeEdgeKind::DomainOwnsCode) continue;
        const auto owner = shown.find(edge.from);
        if (owner != shown.end()) owner->second->owned_code_symbol_ids.push_back(edge.to);
    }
    return out;
}

Offer offer_domain_map(project::AnalysisDesk& desk) {
    return {.number = OperationNumber::DomainMapRead,
            .name = "domain-map",
            .units = 4,
            .depth = 2,
            .per_project = 4,
            .callers = {"praeforma"},
            .prepare = [&desk](Arguments& arguments) {
                Query query;
                query.project = arguments.project();
                query.limit = static_cast<std::size_t>(arguments.integer("limit", 1, 500, 200));
                query.after = arguments.text("after", {.least = 1, .most = 512});
                return Prepared{.project = query.project,
                                .body = [&desk, query](Job& job) { read(job, desk, query); }};
            }};
}

} // namespace anatomia::service
