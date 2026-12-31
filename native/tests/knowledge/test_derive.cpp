#include "core/analyze.hpp"
#include "derive_cases.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/scene/inventory.hpp"
#include "knowledge/scene/projection.hpp"
#include "knowledge/scene/reader.hpp"
#include "knowledge/scene/relationships.hpp"

#include <algorithm>
#include <sstream>

namespace anatomia::knowledge {
namespace {
using Seeds = std::vector<SceneDefinitionSeed>;

core::AnalysisContext local_context() {
    core::AnalysisContext ctx{};
    ctx.repo_path = "/repo";
    graph::CodeGraph code;
    for (const std::string id : {"a", "b"}) {
        CodeNode node;
        node.id = AnchorId{id};
        node.name = id;
        node.signature_shape = id + "()";
        node.source_range = {{2, 0}, {4, 0}, "/repo/src/" + id + ".ts"};
        code.nodes.set(node.id, node);
    }
    const Edge edge{AnchorId{"a"}, AnchorId{"b"}, EdgeKind::Calls};
    code.edges.push_back(edge);
    code.adjacency.set(edge.from, {edge});
    code.reverse_adjacency.set(edge.to, {edge});
    ctx.graph = graph::InMemoryCodeGraph{std::move(code)};
    SpecClause clause{};
    clause.id = "spec:1";
    clause.document_id = "doc";
    clause.heading = "Item";
    clause.source_file = "spec/item.md";
    clause.text = "Details";
    clause.revision_hash = "rev";
    ctx.spec_clauses = std::vector<SpecClause>{clause};
    ctx.links = std::vector<Link>{{edge.to, clause.id, 1, LinkEvidence::Explicit, {}},
                                  {edge.from, clause.id, 0.5, LinkEvidence::Semantic, {}}};
    return ctx;
}

Seeds definitions(const std::string& revision) {
    Seeds seeds;
    seeds.reserve(2);
    for (const std::string route : {"/cafe", "/item"}) {
        SceneDefinitionSeed seed;
        SceneIdentityInput input;
        input.project_id = "demo";
        input.route_id = route;
        input.source_identity = "src/ui.ts";
        static_cast<SceneIdentity&>(seed) = resolve_scene_identity(input).value();
        seed.reference_keys = {route};
        seed.label = route == "/cafe" ? "Cafe\u0301" : "商品";
        seed.kind = "page";
        seed.origin = SceneDefinitionOrigin::Route;
        seed.source_revision = revision;
        seed.source_anchor = {"src/ui.ts", 1, 2, "test", "route"};
        seed.entry_anchor_ids = {route == "/cafe" ? "a" : "b"};
        if (route == "/cafe") {
            seed.contains_refs = {"/item"};
            seed.transition_refs = {"/item"};
        }
        seeds.push_back(std::move(seed));
    }
    return seeds;
}

void check_seeds(const Seeds& seeds, const Json& expected) {
    Json array = Json::array();
    for (const auto& seed : seeds) array.push_back(detail::definition_json(seed));
    const auto actual = canonical_json(array).value();
    const auto reference = canonical_json(expected).value();
    LAPILLI_CHECK_EQ(actual, reference);
}

constexpr auto kReachability =
    "derive scene identities, reachability, approved spec links and exact OKF artifacts";
LAPILLI_TEST(kReachability) {
    const auto row = cases::derive_fixture().at("scene");
    const auto revision = cases::field(row, "sourceRevision");
    const auto ctx = local_context();
    const auto graph = cases::screen_fixture();
    check_seeds(inventory_screen_scenes("demo", ctx, graph, revision).value(),
                row.at("screenInventory"));
    const auto seeds = definitions(revision);
    check_seeds(seeds, row.at("definitions"));
    const KnowledgeGraph empty;
    const auto derived =
        derive_canonical_scene_graph({"demo", revision, ctx, seeds, empty}).value();
    cases::check_records(derived, row);
    const auto head = cases::field(row.at("current").at("manifest"), "knowledgeHead");
    const auto projection = build_scene_projection(derived, head).value();
    cases::check_artifacts(projection.artifacts, row.at("artifacts"));
    const auto previous = inventory_from_manifest(projection.manifest);
    Seeds current{previous.at(0)};
    current.at(0).scene_id = "updated";
    check_seeds(reconcile_scene_inventory(previous, current), row.at("reconciled"));
}

constexpr auto kReferences =
    "disambiguate scene references by directory, retain manual records and reject duplicate IDs";
LAPILLI_TEST(kReferences) {
    auto seeds = definitions("rev");
    auto ctx = local_context();
    KnowledgeGraph state;
    const auto derive = [&](const KnowledgeGraph& prior) {
        return derive_canonical_scene_graph({"demo", "rev", ctx, seeds, prior});
    };
    seeds.push_back(seeds.at(1));
    LAPILLI_CHECK(!derive(state));
    seeds.at(2).scene_id = "other";
    LAPILLI_CHECK(!derive(state));
    seeds.at(2).source_anchor.path = "other/ui.ts";
    const auto unique = derive(state).value();
    const auto& parent =
        unique.scenes.at(0).id == seeds.at(0).scene_id ? unique.scenes.at(0) : unique.scenes.at(1);
    LAPILLI_CHECK_EQ(parent.contained_scene_ids.at(0), seeds.at(1).scene_id);
    const auto& symbol = parent.entry_code_symbol_ids.at(0);
    KnowledgeNode node{};
    node.id = symbol;
    node.kind = KnowledgeNodeKind::CodeSymbol;
    state.nodes.set(symbol, node);
    state.edges.set(
        "owner", KnowledgeEdge{"owner", KnowledgeEdgeKind::DomainOwnsCode, "domain", symbol, {}});
    const auto updated = derive(state).value();
    LAPILLI_CHECK(
        std::ranges::none_of(updated.nodes, [&](const auto& n) { return n.id == symbol; }));
    LAPILLI_CHECK(std::ranges::any_of(updated.edges, [](const auto& edge) {
        return edge.kind == KnowledgeEdgeKind::SceneActivatesDomain && edge.to == "domain";
    }));
    seeds.at(2).tombstone = true;
    seeds.at(2).source_anchor.path = seeds.at(1).source_anchor.path;
    LAPILLI_CHECK(derive(state).has_value());
}

// Compare optional fields exactly, including notes that only contain a label.
void check_annotations(const SceneInspection& view, const Json& row) {
    for (std::size_t i = 0; i < view.scenes.size(); ++i) {
        const auto& annotation = view.scenes.at(i).annotation;
        const auto& reference = row.at("scenes").at(i).at("annotation");
        LAPILLI_CHECK_EQ(annotation.has_value(), !reference.is_null());
        if (!annotation) continue;
        Json fields = {{"sceneId", annotation->scene_id}};
        if (annotation->label) fields["label"] = *annotation->label;
        if (annotation->description) fields["description"] = *annotation->description;
        if (annotation->review_note) fields["reviewNote"] = *annotation->review_note;
        const auto actual_note = canonical_json(fields).value();
        const auto original_note = canonical_json(reference).value();
        LAPILLI_CHECK_EQ(actual_note, original_note);
    }
}

void check_original_snapshot(const std::filesystem::path& path, const std::string& line) {
    const auto message = lapilli::json::parse(line);
    const auto row = lapilli::json::parse(cases::field(message.at("content").at(0), "text"));
    const auto& manifest = row.at("manifest");
    lapilli::fs::write_file(path, lapilli::json::stringify(manifest));
    std::vector<SceneAnnotation> notes;
    for (const auto& scene : row.at("scenes")) {
        if (!scene.at("annotation").is_null())
            notes.push_back(validate_scene_annotation(scene.at("annotation")).value());
    }
    const auto view = read_scene_manifest(lapilli::fs::to_utf8(path), {}, notes).value();
    const auto encoded = canonical_json(detail::scene_manifest_json(view.manifest)).value();
    const auto original = canonical_json(manifest).value();
    LAPILLI_CHECK_EQ(encoded, original);
    LAPILLI_CHECK_EQ(view.stale, row.at("stale").get<bool>());
    LAPILLI_CHECK_EQ(view.scenes.size(), row.at("scenes").size());
    check_annotations(view, row);
}

constexpr auto kOriginalAnnotations =
    "read the original Node scene snapshots before and after annotation";
LAPILLI_TEST(kOriginalAnnotations) {
    cases::Directory dir;
    const auto path = dir.scratch_path() / "manifest.json";
    std::istringstream input{cases::read_bytes("../../ref-knowledge/annotations.golden")};
    std::string line;
    std::size_t count = 0;
    while (std::getline(input, line)) {
        check_original_snapshot(path, line);
        ++count;
    }
    LAPILLI_CHECK_EQ(count, 2U);
}
} // namespace
} // namespace anatomia::knowledge
