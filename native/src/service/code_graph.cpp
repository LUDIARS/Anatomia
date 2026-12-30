// Domain: delivery-surface
// @spec code.graph.select
#include "service/code_graph.hpp"

#include "common/js/text.hpp"
#include "fs/repo_path.hpp"
#include "service/analysis_step.hpp"
#include "service/budget.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <span>
#include <string_view>
#include <tuple>
#include <utility>

namespace anatomia::service {
namespace {
using portus::Json;

constexpr std::size_t kMostEdges = 4000;
constexpr std::size_t kMostNameLength = 256;

std::string_view name_of(NodeKind kind) {
    switch (kind) {
        case NodeKind::Function: return "function";
        case NodeKind::Method: return "method";
        case NodeKind::Class: return "class";
        case NodeKind::Module: return "module";
        case NodeKind::File: break;
    }
    return "file";
}

std::string_view name_of(EdgeKind kind) {
    switch (kind) {
        case EdgeKind::Calls: return "calls";
        case EdgeKind::Depends: return "depends";
        case EdgeKind::Reads: return "reads";
        case EdgeKind::Writes: return "writes";
        case EdgeKind::Implements: return "implements";
        case EdgeKind::Overrides: return "overrides";
        case EdgeKind::Includes: break;
    }
    return "includes";
}

std::string lower(std::string_view text) {
    auto out = js::to_lower(text);
    return out ? std::move(*out) : lapilli::text::ascii_lower(text);
}

// A node of the graph with what the selection compares.
struct Candidate {
    const CodeNode* node = nullptr;
    std::string path;
};

class Selector {
public:
    Selector(const core::AnalysisContext& context, const GraphSelection& selection)
        : context_(context), selection_(selection), graph_(context.graph.raw()) {
        for (const auto& domain : domains()) {
            for (const auto& anchor : domain.implementors)
                owners_.try_emplace(anchor.value, domain.domain);
        }
    }

    Json run() {
        pick_domains();
        pick_symbols();
        pick_terms();
        auto chosen = candidates(picked_);
        follow_calls(chosen);
        return render(chosen);
    }

private:
    [[nodiscard]] std::span<const core::DetectionResult> domains() const {
        if (!context_.domains) return {};
        return *context_.domains;
    }

    void pick_domains() {
        for (const auto& wanted : selection_.domains) {
            const auto name = lower(wanted);
            bool known = false;
            for (const auto& domain : domains()) {
                if (lower(domain.domain) != name) continue;
                known = true;
                for (const auto& anchor : domain.implementors) picked_.insert(anchor.value);
            }
            if (!known) unknown_.push_back(wanted);
        }
    }

    void pick_symbols() {
        for (const auto& wanted : selection_.symbols) {
            if (graph_.nodes.has(AnchorId{wanted}))
                picked_.insert(wanted);
            else
                unknown_.push_back(wanted);
        }
    }

    void pick_terms() {
        std::vector<std::pair<std::string, bool>> terms;
        for (const auto& term : selection_.terms) terms.emplace_back(lower(term), false);
        if (terms.empty()) return;
        for (const auto& [id, node] : graph_.nodes) {
            const auto name = lower(node.name);
            const auto path = lower(relative(node));
            for (auto& [term, found] : terms) {
                if (name.find(term) == std::string::npos && path.find(term) == std::string::npos)
                    continue;
                found = true;
                picked_.insert(id.value);
            }
        }
        for (std::size_t i = 0; i < terms.size(); ++i)
            if (!terms[i].second) unknown_.push_back(selection_.terms[i]);
    }

    [[nodiscard]] std::string relative(const CodeNode& node) const {
        return fs::to_repo_relative(node.source_range.file_path, context_.repo_path);
    }

    // By name, then id.
    [[nodiscard]] std::vector<Candidate> candidates(const std::set<std::string>& ids) const {
        std::vector<Candidate> out;
        for (const auto& id : ids) {
            if (const auto* node = graph_.nodes.get(AnchorId{id}))
                out.push_back({.node = node, .path = relative(*node)});
        }
        std::ranges::sort(out, [](const Candidate& a, const Candidate& b) {
            return std::tie(a.node->name, a.node->id.value) <
                   std::tie(b.node->name, b.node->id.value);
        });
        return out;
    }

    // Each step adds what the last one calls, behind everything that was chosen before.
    void follow_calls(std::vector<Candidate>& chosen) {
        auto step = chosen;
        for (std::size_t depth = 0; depth < selection_.depth && !step.empty(); ++depth) {
            std::set<std::string> next;
            for (const auto& candidate : step) {
                for (const auto& edge :
                     context_.graph.edges_from(candidate.node->id, EdgeKind::Calls)) {
                    if (picked_.insert(edge.to.value).second) next.insert(edge.to.value);
                }
            }
            step = candidates(next);
            chosen.insert(chosen.end(), step.begin(), step.end());
        }
    }

    Json render(const std::vector<Candidate>& chosen) {
        Budget budget;
        bool truncated = false;
        Json unknown = Json::array();
        for (const auto& name : unknown_) {
            truncated = truncated || !budget.take(name);
            unknown.push_back(name);
        }
        Json nodes = Json::array();
        std::set<std::string_view> shown;
        for (const auto& candidate : chosen) {
            auto row = render(candidate);
            if (shown.size() == selection_.limit || !budget.take(row)) {
                truncated = true;
                break;
            }
            shown.insert(candidate.node->id.value);
            nodes.push_back(std::move(row));
        }
        Json edges = Json::array();
        for (const auto& [from, to, kind] : edges_between(shown)) {
            auto row = Json::object({{"from", from}, {"to", to}, {"kind", kind}});
            if (edges.items().size() == kMostEdges || !budget.take(row)) {
                truncated = true;
                break;
            }
            edges.push_back(std::move(row));
        }
        return Json::object({{"nodes", std::move(nodes)},
                             {"edges", std::move(edges)},
                             {"unknown", std::move(unknown)},
                             {"truncated", truncated}});
    }

    [[nodiscard]] Json render(const Candidate& candidate) const {
        const auto& node = *candidate.node;
        const auto owner = owners_.find(node.id.value);
        return Json::object({{"id", node.id.value},
                             {"name", cut(node.name, kMostNameLength)},
                             {"kind", name_of(node.kind)},
                             {"path", candidate.path},
                             {"startLine", node.source_range.start.line + 1},
                             {"domain", owner == owners_.end() ? Json() : Json(owner->second)}});
    }

    using Row = std::tuple<std::string_view, std::string_view, std::string_view>;
    [[nodiscard]] std::set<Row> edges_between(const std::set<std::string_view>& shown) const {
        std::set<Row> out;
        for (const auto& edge : graph_.edges) {
            if (shown.contains(edge.from.value) && shown.contains(edge.to.value))
                out.emplace(edge.from.value, edge.to.value, name_of(edge.kind));
        }
        return out;
    }

    const core::AnalysisContext& context_;
    const GraphSelection& selection_;
    const graph::CodeGraph& graph_;
    // The first domain in definition order that owns the anchor.
    std::map<std::string, std::string, std::less<>> owners_;
    std::set<std::string> picked_;
    std::vector<std::string> unknown_;
};

void select(Job& job, project::AnalysisDesk& desk, const std::string& project,
            const GraphSelection& selection) {
    const auto analysis = job.add(job.root(), {.name = "analysis"});
    const auto select = job.add(job.root(), {.name = "select", .after = analysis});
    const auto analyzed = analyze(job, desk, project, analysis);
    if (!analyzed || !job.start(select)) return;
    auto result = select_code_graph(*analyzed->context, selection);
    auto data = Json::object({{"sourceRevision", revision_of(*analyzed)},
                              {"nodes", result.at("nodes").items().size()},
                              {"edges", result.at("edges").items().size()},
                              {"truncated", result.at("truncated")}});
    job.succeed(select, std::move(result));
    job.finish(std::move(data));
}
} // namespace

Json select_code_graph(const core::AnalysisContext& context, const GraphSelection& selection) {
    return Selector(context, selection).run();
}

Offer offer_code_graph(project::AnalysisDesk& desk) {
    return {.number = OperationNumber::CodeGraphSelect,
            .name = "code-graph-select",
            .retain = std::chrono::minutes(10),
            .units = 3,
            .depth = 2,
            .per_project = 8,
            .callers = {"praeforma"},
            .prepare = [&desk](Arguments& arguments) {
                Prepared out;
                out.project = arguments.project();
                GraphSelection selection;
                selection.domains = arguments.texts("domains", 32, {.least = 1, .most = 256});
                selection.symbols = arguments.texts("symbols", 64, {.least = 1, .most = 512});
                selection.terms = arguments.texts("terms", 16, {.least = 2, .most = 64});
                selection.depth = static_cast<std::size_t>(arguments.integer("depth", 0, 3, 0));
                selection.limit =
                    static_cast<std::size_t>(arguments.integer("limit", 1, 1000, 300));
                arguments.require(!selection.domains.empty() || !selection.symbols.empty() ||
                                      !selection.terms.empty(),
                                  "one of domains, symbols and terms is required");
                out.body = [&desk, project = out.project, selection = std::move(selection)](
                               Job& job) { select(job, desk, project, selection); };
                return out;
            }};
}

} // namespace anatomia::service
