// Domain: delivery-surface
// @spec scene.graph.read
#include "service/scene_graph.hpp"

#include "service/analysis_step.hpp"
#include "service/budget.hpp"

#include <lapilli/crypto.hpp>

#include <algorithm>
#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string_view>
#include <utility>

namespace anatomia::service {
namespace {
using portus::Json;

constexpr std::size_t kMostScenes = 500;
constexpr std::size_t kMostEdges = 2000;
constexpr std::size_t kMostDetails = 32;
constexpr std::size_t kMostRelated = 100;
constexpr std::size_t kMostElements = 50;
constexpr std::size_t kMostName = 256;
constexpr std::size_t kMostDescription = 1000;
constexpr std::size_t kKeyLength = 24;

struct Query {
    std::string project;
    std::vector<std::string> scenes;
    std::optional<std::string> after;
    bool detail = true;
};

struct Failure {
    std::string_view kind;
    bool retryable;
};

Failure describe(SceneProblem problem) {
    switch (problem) {
        case SceneProblem::Conflict: return {"derive-conflict", false};
        case SceneProblem::SourceChanged: return {"source-changed", true};
        case SceneProblem::Unreadable: break;
    }
    return {"source-unreadable", false};
}

void fail(Job& job, const std::string& unit, SceneProblem problem) {
    const auto failure = describe(problem);
    job.fail(unit, std::string(failure.kind), failure.retryable);
}

std::string_view name_of(knowledge::SceneDefinitionOrigin origin) {
    switch (origin) {
        case knowledge::SceneDefinitionOrigin::EngineAsset: return "engine-asset";
        case knowledge::SceneDefinitionOrigin::Route: return "route";
        case knowledge::SceneDefinitionOrigin::Workflow: return "workflow";
        case knowledge::SceneDefinitionOrigin::StaticCode: break;
    }
    return "static-code";
}

// An entity id holds characters that a unit key may not.
std::string key_of(std::string_view entity) {
    return lapilli::crypto::sha256_hex(entity).substr(0, kKeyLength);
}

Json or_null(const std::optional<std::string>& text) { return text ? Json(*text) : Json(); }

Json render_place(const knowledge::SceneSourceAnchor& anchor) {
    return Json::object(
        {{"path", anchor.path}, {"startLine", anchor.start_line}, {"endLine", anchor.end_line}});
}

// The living scenes by id. The set that they point into must outlive them.
using Living = std::map<std::string_view, const SceneRow*>;

Living living(const SceneSet& set) {
    Living out;
    for (const auto& scene : set.scenes)
        if (!scene.tombstone) out.emplace(scene.id, &scene);
    return out;
}

Json render_scene(const SceneRow& scene) {
    const auto& note = scene.annotation;
    Json anchor;
    if (!scene.source_anchor.path.empty()) {
        anchor = render_place(scene.source_anchor);
        anchor.set("detector", cut(scene.source_anchor.detector, kMostName));
        anchor.set("reason", cut(scene.source_anchor.reason, kMostName));
    }
    const auto description =
        note && note->description ? Json(cut(*note->description, kMostDescription)) : Json();
    return Json::object(
        {{"id", scene.id},
         {"key", key_of(scene.id)},
         {"label", cut(note && note->label ? *note->label : scene.label, kMostName)},
         {"kind", cut(scene.kind, kMostName)},
         {"origin", name_of(scene.origin)},
         {"description", description},
         {"anchor", std::move(anchor)}});
}

// Scenes in the order of their ids, each with the edges that leave it.
class Page {
public:
    explicit Page(const Living& all) : all_(all) {}

    // False when the scene has no room. The first one always has, with the edges that fit.
    bool take(const SceneRow& scene) {
        if (shown_.size() == kMostScenes) return false;
        auto budget = budget_;
        auto row = render_scene(scene);
        if (!budget.take(row)) return false;
        Json::Array edges;
        const auto add = [&](const std::vector<std::string>& targets, const char* kind) {
            return std::ranges::all_of(targets, [&](const std::string& to) {
                if (!all_.contains(to)) return true;
                auto edge = Json::object({{"from", scene.id}, {"to", to}, {"kind", kind}});
                if (edges_.size() + edges.size() == kMostEdges || !budget.take(edge)) return false;
                edges.push_back(std::move(edge));
                return true;
            });
        };
        const bool whole = add(scene.contained_scene_ids, "contains") &&
                           add(scene.transition_scene_ids, "transitions");
        if (!whole && !shown_.empty()) return false;
        budget_ = budget;
        scenes_.push_back(std::move(row));
        edges_.insert(edges_.end(), edges.begin(), edges.end());
        shown_.push_back(&scene);
        return true;
    }
    [[nodiscard]] const std::vector<const SceneRow*>& shown() const { return shown_; }
    [[nodiscard]] Json render(const std::optional<std::string>& next) {
        return Json::object({{"scenes", std::move(scenes_)},
                             {"edges", std::move(edges_)},
                             {"next", or_null(next)}});
    }

private:
    const Living& all_;
    Budget budget_;
    std::vector<const SceneRow*> shown_;
    Json::Array scenes_;
    Json::Array edges_;
};

Json render_detail(const SceneRow& scene) {
    Budget budget;
    bool truncated = false;
    const auto list = [&](const auto& items, std::size_t most, const auto& render) {
        Json::Array out;
        for (const auto& item : items) {
            Json row = render(item);
            if (out.size() == most || !budget.take(row)) {
                truncated = true;
                break;
            }
            out.push_back(std::move(row));
        }
        return Json(std::move(out));
    };
    const auto text = [](const std::string& id) { return Json(id); };
    auto domains = list(scene.active_domain_ids, kMostRelated, text);
    auto clauses = list(scene.related_spec_clause_ids, kMostRelated, text);
    auto elements =
        list(scene.elements, kMostElements, [](const knowledge::CanonicalSceneElement& element) {
            return Json::object({{"id", element.id},
                                 {"label", cut(element.label, kMostName)},
                                 {"anchor", render_place(element.source_anchor)}});
        });
    return Json::object({{"id", scene.id},
                         {"domains", std::move(domains)},
                         {"specClauses", std::move(clauses)},
                         {"elements", std::move(elements)},
                         {"entrySymbols", scene.entry_code_symbol_ids.size()},
                         {"reachedSymbols", scene.reached_code_symbol_ids.size()},
                         {"truncated", truncated}});
}

// A scene that was asked for by its id and is not in the answer.
struct Lost {
    std::string id;
    std::string reason;
};

class Reading {
public:
    Reading(Job& job, project::AnalysisDesk& desk, const SceneSource& source, const Query& query)
        : job_(job), desk_(desk), source_(source), query_(query) {}

    void run() {
        const auto manifest = job_.add(job_.root(), {.name = "manifest"});
        const auto definitions = job_.add(job_.root(), {.name = "definitions", .after = manifest});
        const auto graph = job_.add(job_.root(), {.name = "graph", .after = definitions});
        if (!read_stored(manifest) || !define(definitions)) return;
        show(graph);
    }

private:
    bool read_stored(const std::string& unit) {
        if (!job_.start(unit)) return false;
        project_ = desk_.find(query_.project);
        auto stored =
            project_ ? source_.read(*project_)
                     : Expected<StoredScenes, SceneProblem>(Unexpected(SceneProblem::Unreadable));
        if (!stored) {
            fail(job_, unit, stored.error());
            return false;
        }
        stored_ = std::move(*stored);
        Json reasons = Json::array();
        for (const auto& reason : stored_.stale_reasons) reasons.push_back(reason);
        job_.succeed(unit, Json::object({{"present", stored_.present},
                                         {"stale", !stored_.stale_reasons.empty()},
                                         {"staleReasons", std::move(reasons)},
                                         {"knowledgeHead", or_null(stored_.knowledge_head)}}));
        return true;
    }

    bool define(const std::string& unit) {
        if (!job_.start(unit)) return false;
        canonical_ = stored_.present && stored_.stale_reasons.empty();
        if (canonical_)
            set_ = &stored_;
        else if (!derive(unit))
            return false;
        living_ = living(*set_);
        job_.succeed(unit, Json::object({{"basis", basis()},
                                         {"sourceRevision", set_->source_revision},
                                         {"total", living_.size()},
                                         {"tombstones", set_->scenes.size() - living_.size()}}));
        return true;
    }

    bool derive(const std::string& parent) {
        const auto analysis = job_.add(parent, {.name = "analysis"});
        const auto unit = job_.add(parent, {.name = "derive", .after = analysis});
        // Without room for them the parent has failed already.
        if (analysis.empty() || unit.empty()) return false;
        const auto analyzed = analyze(job_, desk_, query_.project, analysis);
        if (!analyzed || !job_.start(unit)) return false;
        auto derived = source_.derive(*project_, *analyzed, stored_);
        if (!derived) {
            fail(job_, unit, derived.error());
            return false;
        }
        derived_ = std::move(*derived);
        set_ = &derived_;
        const auto before = living(stored_);
        const auto now = living(derived_);
        const auto missing_in = [](const Living& from, const Living& in) {
            return std::ranges::count_if(
                from, [&in](const auto& scene) { return !in.contains(scene.first); });
        };
        job_.succeed(unit, Json::object({{"scenes", now.size()},
                                         {"added", missing_in(now, before)},
                                         {"removed", missing_in(before, now)}}));
        return true;
    }

    void show(const std::string& unit) {
        if (!job_.start(unit)) return;
        auto at = living_.begin();
        if (query_.after) {
            at = living_.find(*query_.after);
            if (at == living_.end()) return job_.fail(unit, "cursor-invalid", false);
            ++at;
        }
        Page page(living_);
        std::vector<Lost> lost;
        std::optional<std::string> next;
        if (query_.scenes.empty()) {
            while (at != living_.end() && page.take(*at->second)) ++at;
            if (at != living_.end() && !page.shown().empty()) next = page.shown().back()->id;
        } else {
            for (const auto& id : std::set(query_.scenes.begin(), query_.scenes.end())) {
                const auto found = living_.find(id);
                if (found == living_.end())
                    lost.push_back({.id = id, .reason = "scene-not-found"});
                else if (!page.take(*found->second))
                    lost.push_back({.id = id, .reason = "result-too-large"});
            }
        }
        const auto details = page.shown().size() + lost.size();
        job_.publish(unit, page.render(next));
        if (query_.detail) {
            if (details > std::min(kMostDetails, job_.room()))
                return job_.fail(unit, "unit-limit", false);
            show_details(unit, page.shown(), lost);
        } else {
            job_.succeed(unit);
        }
        finish(next, lost);
    }

    void show_details(const std::string& parent, const std::vector<const SceneRow*>& shown,
                      const std::vector<Lost>& lost) {
        const auto add = [&](const std::string& id) {
            return job_.add(
                parent,
                {.name = "scene-detail", .after = {}, .key = key_of(id), .required = false});
        };
        std::vector<std::string> units;
        units.reserve(shown.size() + lost.size());
        for (const auto* scene : shown) units.push_back(add(scene->id));
        for (const auto& scene : lost) units.push_back(add(scene.id));
        job_.succeed(parent);
        for (std::size_t i = 0; i < units.size(); ++i) {
            if (!job_.start(units[i])) return;
            if (i < shown.size())
                job_.succeed(units[i], render_detail(*shown[i]));
            else
                job_.fail(units[i], lost[i - shown.size()].reason, false);
        }
    }

    void finish(const std::optional<std::string>& next, const std::vector<Lost>& lost) {
        Json failed = Json::array();
        for (const auto& scene : lost) failed.push_back(scene.id);
        job_.finish(Json::object({{"basis", basis()},
                                  {"sourceRevision", set_->source_revision},
                                  {"knowledgeHead", or_null(stored_.knowledge_head)},
                                  {"total", living_.size()},
                                  {"next", or_null(next)},
                                  {"failed", std::move(failed)}}));
    }

    [[nodiscard]] const char* basis() const { return canonical_ ? "canonical" : "derived"; }

    Job& job_;
    project::AnalysisDesk& desk_;
    const SceneSource& source_;
    const Query& query_;
    std::optional<project::Project> project_;
    StoredScenes stored_;
    SceneSet derived_;
    // The one of the two that is shown.
    const SceneSet* set_ = nullptr;
    Living living_;
    bool canonical_ = false;
};
} // namespace

Offer offer_scene_graph(project::AnalysisDesk& desk, SceneSource source) {
    const auto shared = std::make_shared<const SceneSource>(std::move(source));
    return {.number = OperationNumber::SceneGraphRead,
            .name = "scene-graph",
            .units = 4,
            .depth = 3,
            .per_project = 4,
            .callers = {"praeforma"},
            .prepare = [&desk, shared](Arguments& arguments) {
                Query query;
                query.project = arguments.project();
                query.scenes = arguments.texts("scenes", 32, {.least = 1, .most = 512});
                query.after = arguments.text("after", {.least = 1, .most = 512});
                query.detail = arguments.flag("detail", true);
                arguments.require(query.scenes.empty() || !query.after,
                                  "scenes and after cannot be used together");
                return Prepared{.project = query.project, .body = [&desk, shared, query](Job& job) {
                                    Reading(job, desk, *shared, query).run();
                                }};
            }};
}

} // namespace anatomia::service
