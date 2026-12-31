#include "knowledge/scene/projection.hpp"

#include "knowledge/canonical_json.hpp"
#include "knowledge/log_record.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"
#include "knowledge/projection_text.hpp"

#include <lapilli/text.hpp>

#include <set>
#include <stdexcept>

namespace anatomia::knowledge {
namespace {
void append_section(std::string& bytes, std::string_view heading,
                    const std::vector<std::string>& items) {
    bytes += "\n## ";
    bytes += heading;
    bytes += "\n\n";
    if (items.empty()) bytes += "- (none)\n";
    for (const auto& item : items) bytes += "- " + item + "\n";
}

KnowledgeResult<std::string> edge_lines(const CanonicalSceneGraph& graph) {
    std::string result;
    for (const auto& edge : graph.edges) {
        const auto name = detail::kEdgeRules.at(static_cast<std::size_t>(edge.kind)).name;
        Json record = {{"id", edge.id}, {"kind", name}, {"from", edge.from}, {"to", edge.to}};
        if (edge.evidence) record["evidence"] = *edge.evidence;
        auto bytes = canonical_json(record);
        if (!bytes) return Unexpected{bytes.error()};
        result += *bytes + "\n";
    }
    return result;
}
} // namespace

KnowledgeResult<std::string> render_scene_okf(const CanonicalScene& scene,
                                              const CanonicalSceneGraph& graph) {
    try {
        const std::set<std::string> direct(scene.entry_code_symbol_ids.begin(),
                                           scene.entry_code_symbol_ids.end());
        std::vector<std::string> reached;
        for (const auto& id : scene.reached_code_symbol_ids)
            if (!direct.contains(id)) reached.push_back(id);
        std::string output = "---\ntype: data\ntitle: " + detail::yaml_string(scene.label) +
                             "\nservice: " + detail::yaml_string(graph.project_id);
        output += "\nstatus: implemented\nx-anatomia:\n  kind: scene\n  id: " +
                  detail::yaml_string(scene.id);
        output +=
            "\n  generated: true\n  source-revision: " + detail::yaml_string(graph.source_revision);
        output += "\n  source-fingerprint: " + detail::yaml_string(graph.definition_fingerprint);
        output += "\n  generator-schema: 1\n---\n\n# " + scene.label + "\n\nDefinition origin: ";
        output += detail::scene_origin_name(scene.origin);
        output += "; identity: ";
        output += detail::identity_basis_name(scene.identity_basis);
        const auto& source = scene.source_anchor;
        output += ".\nSource: " + source.path + ":" + std::to_string(source.start_line) + " (" +
                  source.reason + ")\n";
        append_section(output, "Entry CodeSymbols", scene.entry_code_symbol_ids);
        append_section(output, "Reached CodeSymbols (non-entry)", reached);
        std::vector<std::string> elements;
        for (const auto& item : scene.elements) {
            auto joined = lapilli::text::js_join(item.realized_by_code_symbol_ids, ", ");
            elements.push_back(item.id + " -> " + (joined.empty() ? "(none)" : joined));
        }
        append_section(output, "Elements", elements);
        append_section(output, "Transitions", scene.transition_scene_ids);
        append_section(output, "Active Domains", scene.active_domain_ids);
        append_section(output, "Related SpecClauses", scene.related_spec_clause_ids);
        output += "\nComplete relations: `../scene-edges.jsonl`.\n";
        return output;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Projection, ex.what());
    }
}

KnowledgeResult<SceneProjection> build_scene_projection(const CanonicalSceneGraph& graph,
                                                        std::string_view knowledge_head) {
    try {
        SceneProjection result;
        result.manifest = {graph.project_id, std::string{knowledge_head}, graph.source_revision,
                           graph.definition_fingerprint, graph.scenes};
        auto bytes = canonical_json(detail::scene_manifest_json(result.manifest));
        if (!bytes) return Unexpected{bytes.error()};
        auto edges = edge_lines(graph);
        if (!edges) return Unexpected{edges.error()};
        result.artifacts.push_back(
            {"scene-manifest.json", *bytes + "\n", "scene-manifest:" + graph.project_id});
        result.artifacts.push_back(
            {"scene-edges.jsonl", std::move(*edges), "scene-edges:" + graph.project_id});
        for (const auto& scene : graph.scenes) {
            auto note = render_scene_okf(scene, graph);
            if (!note) return Unexpected{note.error()};
            result.artifacts.push_back(
                {"scenes/" + detail::okf_file_name(scene.id, "scene"), std::move(*note), scene.id});
        }
        return result;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Projection, ex.what());
    }
}
} // namespace anatomia::knowledge
