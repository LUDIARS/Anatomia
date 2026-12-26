#include "knowledge/migration/plan.hpp"

#include "domains/core/ontology.hpp"
#include "domains/retune/types.hpp"
#include "integral/scene.hpp"
#include "knowledge/base/identity.hpp"
#include "knowledge/canonical_json.hpp"
#include "knowledge/derived.hpp"
#include "knowledge/inspection.hpp"
#include "knowledge/migration/inventory.hpp"
#include "knowledge/persistence.hpp"
#include "screens/types.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>

namespace anatomia::knowledge {
namespace {
using Plan = LegacyMigrationPlan;
using Input = LegacyMigrationPlanView;
using Code = LegacyMigrationConflict::Code;
using Kind = LegacyArtifactKind;
using Strings = std::vector<std::string>;
struct Candidate {
    std::string description;
    Strings sources;
};
using Candidates = lapilli::OrderedMap<std::string, Candidate>;
std::string joined(std::span<const std::string> values) {
    std::string text;
    for (std::size_t i = 0; i < values.size(); ++i) {
        if (i) text += ", ";
        text += values[i];
    }
    return text;
}
std::string artifact_path(const Plan& plan, Kind kind) {
    const auto it = std::ranges::find(plan.inventory, kind, &LegacyArtifactInventory::kind);
    if (it == plan.inventory.end()) throw std::invalid_argument("missing legacy artifact record");
    return it->path;
}
Candidates group_domains(Plan& plan, const LegacyInventoryData& legacy) {
    Candidates groups;
    for (const auto& domain : legacy.domains) {
        const auto& def = *domain.definition;
        auto* prior = groups.get(def.name);
        if (!prior)
            groups.set(def.name, {def.description, {domain.path}});
        else if (prior->description != def.description)
            plan.conflicts.push_back(
                {Code::DuplicateDomain, domain.path, def.name + " has conflicting descriptions"});
        else if (std::ranges::find(prior->sources, domain.path) == prior->sources.end()) {
            prior->sources.push_back(domain.path);
            std::ranges::sort(prior->sources, lapilli::text::JsLess{});
        }
    }
    if (legacy.taxonomy) {
        const auto path = artifact_path(plan, Kind::Taxonomy);
        for (const auto& item : legacy.taxonomy->domains) {
            const auto* prior = groups.get(item.name);
            if (!prior)
                groups.set(item.name, {item.description, {path}});
            else if (prior->description != item.description)
                plan.conflicts.push_back({Code::DuplicateDomain, path,
                                          item.name + " differs between taxonomy and DomainDef"});
        }
    }
    return groups;
}
const KnowledgeNode* existing_domain(const KnowledgeGraph& graph, const std::string& id,
                                     const std::string& name) {
    for (const auto& [key, node] : graph.nodes)
        if (node.kind == KnowledgeNodeKind::Domain &&
            (id == key ||
             (node.data && node.data->contains("name") && node.data->at("name") == name)))
            return &node;
    return nullptr;
}
KnowledgeStatus domain_operations(Plan& plan, const KnowledgeGraph& state,
                                  const Candidates& groups) {
    Strings names;
    for (const auto& [name, item] : groups) names.push_back(name);
    std::ranges::stable_sort(names, detail::precedes_id);
    for (const auto& name : names) {
        const auto& item = *groups.get(name);
        const auto id = domain_entity_id(plan.project_id, name);
        if (!id)
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             std::string{to_string(id.error())});
        if (const auto* existing = existing_domain(state, *id, name)) {
            std::string purpose;
            if (existing->data && existing->data->contains("purpose") &&
                existing->data->at("purpose").is_string())
                purpose = existing->data->at("purpose").get<std::string>();
            if (existing->id != *id || purpose != item.description)
                plan.conflicts.push_back(
                    {Code::DuplicateDomain, joined(item.sources),
                     name + " conflicts with canonical domain " + existing->id});
            continue;
        }
        const auto bytes = canonical_json(
            {{"name", name}, {"description", item.description}, {"sources", item.sources}});
        if (!bytes) return Unexpected{bytes.error()};
        Json data = {{"name", name},
                     {"purpose", item.description},
                     {"responsibilities", Json::array()},
                     {"boundary", {{"inScope", Json::array()}, {"outOfScope", Json::array()}}},
                     {"assignable", true},
                     {"migrationSources", item.sources}};
        const RevisionEvidence revision{
            plan.source_fingerprint, detail::sha256_digest(*bytes), {}, {}};
        plan.transaction_draft.operations.emplace_back(
            UpsertNode{{*id, KnowledgeNodeKind::Domain, Strings{name}, revision, std::move(data)}});
    }
    return std::monostate{};
}
std::string annotation_text(const std::string& project, const std::string& scene,
                            const std::string& label) {
    const auto title = lapilli::json::stringify(label);
    return "---\ntype: data\ntitle: " + title + "\nservice: " + lapilli::json::stringify(project) +
           "\nx-anatomia:\n  kind: scene-annotation\n  scene-id: " +
           lapilli::json::stringify(scene) + "\n  label: " + title +
           "\n---\n\n# Scene display annotation\n\nMigrated from the retained legacy manual-scenes "
           "artifact.\n";
}
void collect_annotations(Plan& plan, const Input& input, std::vector<integral::SceneRef> manual) {
    std::ranges::stable_sort(manual, detail::precedes_id, &integral::SceneRef::id);
    std::span<const CanonicalScene> scenes;
    if (input.scene_manifest) scenes = input.scene_manifest->scenes;
    for (const auto& item : manual) {
        const auto match = std::ranges::find_if(scenes, [&](const auto& scene) {
            return scene.id == item.id || scene.label == item.label ||
                   std::ranges::find(scene.aliases, item.id) != scene.aliases.end() ||
                   std::ranges::find(scene.reference_keys, item.id) != scene.reference_keys.end();
        });
        if (match == scenes.end()) {
            plan.conflicts.push_back({Code::UnmatchedManualScene,
                                      artifact_path(plan, Kind::ManualScenes),
                                      item.id + " cannot be attached to a canonical scene"});
            continue;
        }
        const auto& id = match->id;
        if (std::ranges::find(plan.annotation_writes, id, &LegacyAnnotationWrite::scene_id) !=
            plan.annotation_writes.end()) {
            plan.conflicts.push_back(
                {Code::AnnotationCollision, item.id, "multiple manual scenes resolve to " + id});
            continue;
        }
        const auto path =
            "data/scene-annotations/" + lapilli::crypto::sha256_hex(id).substr(0, 20) + ".md";
        const auto content =
            annotation_text(plan.project_id, id, item.label.value_or(match->label));
        const auto old = detail::read_optional(
            lapilli::fs::from_utf8(detail::artifact_path(input.write_root, path)));
        if (!old)
            plan.annotation_writes.push_back({id, path, content});
        else if (lapilli::text::sanitize_utf8(*old) != content)
            plan.conflicts.push_back(
                {Code::AnnotationCollision, path,
                 "existing annotation for " + id + " differs from migration output"});
    }
}
} // namespace
KnowledgeResult<LegacyMigrationPlan> plan_legacy_knowledge_migration(
    const LegacyMigrationPlanView& input) noexcept {
    try {
        auto legacy = inventory_legacy_knowledge(input.project);
        if (!legacy) return Unexpected{legacy.error()};
        Plan plan;
        plan.project_id = input.project.id;
        plan.expected_head = input.state.head;
        plan.inventory = std::move(legacy->artifacts);
        plan.conflicts = std::move(legacy->conflicts);
        if (!legacy->manual_scenes.empty() && !input.scene_manifest_stale_reasons.empty())
            plan.conflicts.push_back({Code::StaleSceneManifest,
                                      "data/generated/anatomia/scene-manifest.json",
                                      "canonical scene manifest is stale: " +
                                          joined(input.scene_manifest_stale_reasons)});
        auto fingerprint = legacy_inventory_fingerprint(plan.inventory);
        if (!fingerprint) return Unexpected{fingerprint.error()};
        plan.source_fingerprint = std::move(*fingerprint);
        const auto groups = group_domains(plan, *legacy);
        const auto status = domain_operations(plan, input.state, groups);
        if (!status) return Unexpected{status.error()};
        collect_annotations(plan, input, legacy->manual_scenes);
        if (legacy->screens)
            plan.warnings.push_back(
                std::to_string(legacy->screens->screens.size()) +
                " legacy screens inventoried; canonical scene sync remains authoritative");
        for (const auto& scene : legacy->manual_scenes)
            if (!scene.domains.empty())
                plan.warnings.push_back("manual scene " + scene.id +
                                        " domain override is intentionally not migrated");
        const auto key = canonical_json(
            {{"sourceFingerprint", plan.source_fingerprint},
             {"expectedHead", plan.expected_head ? Json(*plan.expected_head) : Json(nullptr)}});
        if (!key) return Unexpected{key.error()};
        auto& draft = plan.transaction_draft;
        draft.transaction_id = "tx:migration/" + lapilli::crypto::sha256_hex(*key).substr(0, 24);
        draft.analysis_snapshot_id = "migration:" + plan.source_fingerprint;
        draft.source_revisions = {{"legacy", plan.source_fingerprint},
                                  {"spec", nullptr},
                                  {"code", nullptr},
                                  {"trace", nullptr}};
        draft.origin = KnowledgeTransactionDraft::Origin::Migration;
        draft.provenance.approval.kind = KnowledgeTransactionDraft::Approval::Kind::Migration;
        plan.can_apply = plan.conflicts.empty();
        return plan;
    } catch (const std::exception& error) {
        return detail::knowledge_failure(KnowledgeError::Io, error.what());
    }
}
} // namespace anatomia::knowledge
