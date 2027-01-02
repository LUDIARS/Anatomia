#include "web_cache/business_domain_view.hpp"

#include "frameworks/scan_text.hpp"
#include "knowledge/domain/relation_types.hpp"
#include "knowledge/domain/ux_critical.hpp"
#include "knowledge/scene/types.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace anatomia::web_cache {
namespace {
using frameworks::scan::compare;
using knowledge::KnowledgeEdgeKind;
using knowledge::KnowledgeNode;
using Ids = std::vector<std::string>;

const Json* field(const std::optional<Json>& data, std::string_view name) {
    if (!data || !data->is_object()) return nullptr;
    const auto found = data->find(name);
    return found == data->end() ? nullptr : &*found;
}

std::string text(const Json* value) {
    return value != nullptr && value->is_string() ? value->get<std::string>() : std::string{};
}

// The strings of an array, without anything else that it holds.
Ids strings(const Json& row, std::string_view name) {
    Ids result;
    const auto found = row.find(name);
    if (found == row.end() || !found->is_array()) return result;
    for (const auto& item : *found)
        if (item.is_string()) result.push_back(item.get<std::string>());
    return result;
}

BusinessDomain::Boundary boundary(const Json* value) {
    if (value == nullptr || !value->is_object()) return {};
    return {strings(*value, "inScope"), strings(*value, "outOfScope")};
}

void sort_ids(Ids& ids) { std::ranges::stable_sort(ids, lapilli::text::JsLess{}); }

std::vector<BusinessDomainRelation> relations_of(const knowledge::KnowledgeGraph& state) {
    std::vector<BusinessDomainRelation> relations;
    for (const auto& [id, edge] : state.edges) {
        if (edge.kind != KnowledgeEdgeKind::DomainRelatesDomain) continue;
        const auto* kind = field(edge.evidence, "relation");
        const bool known = kind != nullptr && knowledge::is_domain_relation_kind(*kind);
        relations.push_back({edge.from, edge.to, known ? text(kind) : "depends-on",
                             text(field(edge.evidence, "rationale"))});
    }
    std::ranges::stable_sort(relations, [](const auto& a, const auto& b) {
        if (const int order = compare(a.from, b.from); order != 0) return order < 0;
        return compare(a.to, b.to) < 0;
    });
    return relations;
}

// Only direct scene and screen entries. The transitive closure would mark nearly every domain.
std::unordered_set<std::string> ux_critical_ids(const knowledge::KnowledgeGraph& state,
                                                const knowledge::SceneInspection& inspection,
                                                std::span<const std::string> screen_files) {
    knowledge::UxCriticalSurface surface;
    surface.screen_files.assign(screen_files.begin(), screen_files.end());
    for (const auto& scene : inspection.scenes)
        if (!scene.tombstone)
            surface.entry_code_symbol_ids.insert(surface.entry_code_symbol_ids.end(),
                                                 scene.entry_code_symbol_ids.begin(),
                                                 scene.entry_code_symbol_ids.end());
    std::unordered_set<std::string> ids;
    for (const auto& finding : knowledge::derive_ux_critical_domains(state, surface))
        if (finding.ux_critical) ids.insert(finding.domain_id);
    return ids;
}

// Everything that the edges of the log say about one domain.
struct Links {
    Ids clauses;
    Ids children;
    std::optional<std::string> parent;
    bool has_code = false;
};

std::unordered_map<std::string, Links> links_of(const knowledge::KnowledgeGraph& state) {
    std::unordered_map<std::string, Links> links;
    for (const auto& [id, edge] : state.edges) {
        if (edge.kind == KnowledgeEdgeKind::DomainOwnsSpec) {
            links[edge.from].clauses.push_back(edge.to);
        } else if (edge.kind == KnowledgeEdgeKind::DomainOwnsCode) {
            links[edge.from].has_code = true;
        } else if (edge.kind == KnowledgeEdgeKind::SubdomainOf) {
            auto& parent = links[edge.from].parent;
            if (!parent) parent = edge.to;
            links[edge.to].children.push_back(edge.from);
        }
    }
    for (auto& [id, row] : links) {
        sort_ids(row.clauses);
        sort_ids(row.children);
    }
    return links;
}

BusinessDomain::SpecRef spec_ref(const std::string& id, const KnowledgeNode* node,
                                 const SpecClause* parsed) {
    BusinessDomain::SpecRef ref;
    ref.id = id;
    if (node != nullptr) {
        ref.heading = text(field(node->data, "heading"));
        ref.excerpt = text(field(node->data, "excerpt"));
    }
    if (ref.heading.empty() && parsed != nullptr) ref.heading = parsed->heading;
    if (ref.heading.empty()) ref.heading = id;
    if (ref.excerpt.empty() && parsed != nullptr) ref.excerpt = parsed->text;
    if (node != nullptr && node->revision.source_path)
        ref.file = *node->revision.source_path;
    else if (parsed != nullptr)
        ref.file = parsed->source_file;
    if (node != nullptr && node->revision.source_range)
        ref.line = node->revision.source_range->start_line;
    else if (parsed != nullptr && parsed->source_lines)
        ref.line = parsed->source_lines->start;
    return ref;
}
} // namespace

BusinessDomainView build_business_domain_view(
    const knowledge::KnowledgeGraph& state,
    const knowledge::DomainCorrespondenceQuery& correspondence,
    const knowledge::SceneInspection& inspection, std::span<const SpecClause> clauses,
    std::span<const std::string> screen_files) {
    std::unordered_map<std::string_view, const SpecClause*> parsed;
    for (const auto& clause : clauses) parsed.insert_or_assign(clause.id, &clause);
    std::unordered_map<std::string, Ids> scenes;
    for (const auto& scene : inspection.scenes)
        if (!scene.tombstone)
            for (const auto& domain : scene.active_domain_ids) scenes[domain].push_back(scene.id);
    std::unordered_map<std::string_view, const knowledge::BusinessDomainCorrespondence*> programs;
    for (const auto& row : correspondence.business_domains)
        programs.insert_or_assign(row.business_domain_id, &row);
    const auto critical = ux_critical_ids(state, inspection, screen_files);
    auto links = links_of(state);

    std::vector<const KnowledgeNode*> nodes;
    for (const auto& [id, node] : state.nodes)
        if (node.kind == knowledge::KnowledgeNodeKind::Domain) nodes.push_back(&node);
    std::ranges::stable_sort(nodes, [](const KnowledgeNode* a, const KnowledgeNode* b) {
        return compare(a->id, b->id) < 0;
    });

    BusinessDomainView view;
    view.relations = relations_of(state);
    for (const auto* node : nodes) {
        auto& link = links[node->id];
        BusinessDomain domain;
        domain.id = node->id;
        domain.name = text(field(node->data, "name"));
        if (domain.name.empty()) domain.name = node->id;
        domain.purpose = text(field(node->data, "purpose"));
        domain.boundary = boundary(field(node->data, "boundary"));
        domain.status = link.has_code          ? "implemented"
                        : link.clauses.empty() ? "missing"
                                               : "spec-only";
        for (const auto& id : link.clauses) {
            const auto clause = parsed.find(id);
            domain.spec_refs.push_back(spec_ref(id, state.nodes.get(id),
                                                clause == parsed.end() ? nullptr : clause->second));
        }
        domain.parent_id = std::move(link.parent);
        domain.child_ids = std::move(link.children);
        if (const auto row = programs.find(node->id); row != programs.end())
            for (const auto& program : row->second->program_domains)
                domain.program_domains.push_back(
                    {program.program_domain_id, program.weight, program.evidence.code_symbols});
        domain.related_scene_ids = std::move(scenes[node->id]);
        sort_ids(domain.related_scene_ids);
        for (const auto& relation : view.relations)
            if (relation.from == node->id) domain.related_domain_ids.push_back(relation.to);
        domain.ux_critical = critical.contains(node->id);
        view.domains.push_back(std::move(domain));
    }
    for (const auto& program : correspondence.program_domains)
        view.unlinked_program_domains.push_back({program.program_domain_id,
                                                 program.unlinked_code_symbol_count,
                                                 program.unlinked_code_symbols});
    return view;
}

} // namespace anatomia::web_cache
