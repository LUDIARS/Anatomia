#include "modules/json.hpp"

namespace anatomia::modules {
namespace {
std::string_view name(ModuleGranularity granularity) {
    return granularity == ModuleGranularity::Class ? "class" : "dir";
}
ModuleGranularity granularity(const Json& value) {
    return value == "class" ? ModuleGranularity::Class : ModuleGranularity::Dir;
}

Json unit_json(const ModuleUnit& unit) {
    auto anchors = Json::array();
    for (const auto& anchor : unit.anchors) anchors.push_back(anchor.value);
    return {{"id", unit.id},
            {"kind", name(unit.kind)},
            {"label", unit.label},
            {"anchors", std::move(anchors)},
            {"files", unit.files}};
}

ModuleUnit read_unit(const Json& value) {
    ModuleUnit unit;
    value.at("id").get_to(unit.id);
    unit.kind = granularity(value.at("kind"));
    value.at("label").get_to(unit.label);
    for (const auto& anchor : value.at("anchors"))
        unit.anchors.push_back({anchor.get<std::string>()});
    value.at("files").get_to(unit.files);
    return unit;
}
} // namespace

Json evaluation_json(const ModuleEvaluation& evaluation) {
    auto units = Json::array();
    for (const auto& unit : evaluation.modules) units.push_back(unit_json(unit));
    auto scores = Json::array();
    for (const auto& score : evaluation.cohesion)
        scores.push_back({{"moduleId", score.module_id},
                          {"internalEdges", score.internal_edges},
                          {"outgoingExternal", score.outgoing_external},
                          {"incomingExternal", score.incoming_external},
                          {"cohesion", score.cohesion},
                          {"size", score.size}});
    auto misfits = Json::array();
    for (const auto& misfit : evaluation.misfits)
        misfits.push_back({{"anchor", misfit.anchor.value},
                           {"name", misfit.name},
                           {"homeModule", misfit.home_module},
                           {"attractedTo", misfit.attracted_to},
                           {"homeTies", misfit.home_ties},
                           {"attractedTies", misfit.attracted_ties}});
    return {{"granularity", name(evaluation.granularity)},
            {"modules", std::move(units)},
            {"cohesion", std::move(scores)},
            {"misfits", std::move(misfits)},
            {"modularity", evaluation.modularity}};
}

std::optional<ModuleEvaluation> read_evaluation(const Json& value) {
    try {
        ModuleEvaluation out;
        out.granularity = granularity(value.at("granularity"));
        for (const auto& unit : value.at("modules")) out.modules.push_back(read_unit(unit));
        for (const auto& row : value.at("cohesion")) {
            auto& score = out.cohesion.emplace_back();
            row.at("moduleId").get_to(score.module_id);
            row.at("internalEdges").get_to(score.internal_edges);
            row.at("outgoingExternal").get_to(score.outgoing_external);
            row.at("incomingExternal").get_to(score.incoming_external);
            row.at("cohesion").get_to(score.cohesion);
            row.at("size").get_to(score.size);
        }
        for (const auto& row : value.at("misfits")) {
            auto& misfit = out.misfits.emplace_back();
            row.at("anchor").get_to(misfit.anchor.value);
            row.at("name").get_to(misfit.name);
            row.at("homeModule").get_to(misfit.home_module);
            row.at("attractedTo").get_to(misfit.attracted_to);
            row.at("homeTies").get_to(misfit.home_ties);
            row.at("attractedTies").get_to(misfit.attracted_ties);
        }
        value.at("modularity").get_to(out.modularity);
        return out;
    } catch (const Json::exception&) {
        return std::nullopt;
    }
}

} // namespace anatomia::modules
