#pragma once

#include "knowledge/log_record.hpp"
#include "knowledge/scene/types.hpp"
#include "screens/types.hpp"
#include "support.hpp"

#include <array>
#include <string_view>

// The inputs of the views as the golden stores them: the wire form of the Node records.
namespace anatomia::tests::web_cache {

[[nodiscard]] inline knowledge::KnowledgeGraph knowledge_graph(const Json& nodes, const Json& edges,
                                                               const Json& more = Json::array()) {
    auto operations = Json::array();
    for (const auto* rows : {&nodes, &more})
        for (const auto& row : *rows)
            operations.push_back({{"op", "upsert-node"}, {"record", row}});
    for (const auto& row : edges) operations.push_back({{"op", "upsert-edge"}, {"record", row}});
    const auto transaction = knowledge::detail::read_transaction({{"transactionId", "t"},
                                                                  {"transactionHash", "h"},
                                                                  {"previousHead", nullptr},
                                                                  {"operations", operations}});
    LAPILLI_CHECK(transaction.has_value());
    knowledge::KnowledgeGraph graph;
    if (const auto status = knowledge::detail::apply_transaction(graph, *transaction); !status)
        throw lapilli::test::Failure(status.error().message);
    return graph;
}

[[nodiscard]] inline knowledge::SceneInspection::Scene scene(const Json& row) {
    knowledge::SceneInspection::Scene result;
    result.id = str(row, "id");
    result.native_identity = str(row, "nativeIdentity");
    result.reference_keys = strings(row, "referenceKeys");
    result.label = str(row, "label");
    result.kind = str(row, "kind");
    result.tombstone = row.at("tombstone").get<bool>();
    result.entry_code_symbol_ids = strings(row, "entryCodeSymbolIds");
    result.reached_code_symbol_ids = strings(row, "reachedCodeSymbolIds");
    result.active_domain_ids = strings(row, "activeDomainIds");
    result.transition_scene_ids = strings(row, "transitionSceneIds");
    for (const auto& element : row.at("elements"))
        result.elements.push_back({str(element, "id"),
                                   str(element, "label"),
                                   {str(element.at("sourceAnchor"), "path"), 1, 2, "d", "r"},
                                   {}});
    if (const auto& annotation = row.at("annotation"); !annotation.is_null()) {
        result.annotation.emplace().scene_id = result.id;
        if (annotation.contains("label")) result.annotation->label = str(annotation, "label");
    }
    return result;
}

// Every sample reaches other symbols, so the reached ids replace the ones of the stored scenes.
[[nodiscard]] inline knowledge::SceneInspection inspection(const Json& scenes) {
    knowledge::SceneInspection result;
    result.manifest.project_id = "shop";
    result.manifest.source_revision = "r1";
    for (const auto& row : scenes) result.scenes.push_back(scene(row));
    return result;
}

template <class Enum, std::size_t N>
[[nodiscard]] Enum named(const std::array<std::string_view, N>& names, const std::string& name) {
    const auto found = std::ranges::find(names, name);
    LAPILLI_CHECK(found != names.end());
    return static_cast<Enum>(found - names.begin());
}

[[nodiscard]] inline screens::ScreenGraph screen_graph(const Json& graph) {
    constexpr std::array<std::string_view, 3> kStacks{"web", "unity", "native"};
    constexpr std::array<std::string_view, 7> kKinds{"page", "view", "panel", "dialog",
                                                     "menu", "hud",  "scene"};
    screens::ScreenGraph result;
    for (const auto& row : graph.at("screens"))
        result.screens.push_back({.name = str(row, "name"),
                                  .file = str(row, "file"),
                                  .line = row.at("line").get<std::size_t>(),
                                  .kind = named<screens::ScreenKind>(kKinds, str(row, "kind")),
                                  .stack = named<screens::ScreenStack>(kStacks, str(row, "stack")),
                                  .route = std::nullopt,
                                  .contains = strings(row, "contains"),
                                  .contains_qualified = std::nullopt,
                                  .navigates_to = strings(row, "navigatesTo"),
                                  .reason = "r",
                                  .domains = {}});
    return result;
}

[[nodiscard]] inline std::vector<SpecClause> spec_clauses(const Json& rows) {
    std::vector<SpecClause> result;
    for (const auto& row : rows) {
        SpecClause clause;
        clause.id = str(row, "id");
        clause.source_file = str(row, "sourceFile");
        clause.heading = str(row, "heading");
        clause.text = str(row, "text");
        if (row.contains("sourceLines")) {
            const auto& lines = row.at("sourceLines");
            clause.source_lines = {lines.at("start").get<std::size_t>(),
                                   lines.at("end").get<std::size_t>()};
        }
        result.push_back(std::move(clause));
    }
    return result;
}

} // namespace anatomia::tests::web_cache
