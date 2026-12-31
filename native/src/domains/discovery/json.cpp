#include "domains/discovery/json.hpp"

#include "modules/types.hpp"

namespace anatomia::domains::discovery {
namespace {
template <class T>
Json list(const std::vector<T>& items) {
    Json rows = Json::array();
    for (const auto& item : items) rows.push_back(to_json(item));
    return rows;
}
} // namespace

Json to_json(const OrphanFunctionLocation& function) {
    return {
        {"anchor", function.anchor.value},
        {"name", function.name},
        {"signature", function.signature},
        {"signatureShape", function.signature_shape},
        {"enclosingType", function.enclosing_type ? Json(*function.enclosing_type) : Json(nullptr)},
        {"reason", OrphanFunctionLocation::kReason},
        {"file", function.file},
        {"line", function.line},
        {"endLine", function.end_line}};
}

Json to_json(const OrphanFeatureGroup& group) {
    return {{"groupId", group.group_id},  {"moduleId", group.module_id},
            {"kind", group.kind},         {"label", group.label},
            {"size", group.size},         {"functionCount", group.function_count},
            {"cohesion", group.cohesion}, {"functions", list(group.functions)}};
}

Json to_json(const OrphanInvestigation& investigation) {
    const bool by_class = investigation.granularity == modules::ModuleGranularity::Class;
    return {{"snapshotId", investigation.snapshot_id},
            {"functions", list(investigation.functions)},
            {"groups", list(investigation.groups)},
            {"candidateGroups", list(investigation.candidate_groups)},
            {"remainingFunctions", list(investigation.remaining_functions)},
            {"minGroupFunctions", investigation.min_group_functions},
            {"granularity", by_class ? "class" : "dir"}};
}

} // namespace anatomia::domains::discovery
