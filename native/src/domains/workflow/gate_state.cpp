#include "domains/workflow/gate_state.hpp"

#include "domains/workflow/support.hpp"

#include <lapilli/crypto.hpp>

namespace anatomia::domains {
namespace {
Json canonical(const Json& item) {
    if (item.is_array()) {
        auto value = Json::array();
        for (const auto& element : item) value.push_back(canonical(element));
        return value;
    }
    if (!item.is_object()) return item;
    workflow::Names keys;
    for (const auto& pair : item.items())
        if (pair.key() != "updatedAt") keys.push_back(pair.key());
    std::ranges::sort(keys, lapilli::text::JsLess{});
    auto value = Json::object();
    for (const auto& key : keys) value[key] = canonical(item.at(key));
    return value;
}
} // namespace
std::string domain_discovery_gate_path(std::string_view repo_root) {
    return workflow::join(repo_root, ".anatomia/domain-discovery-gate.json");
}
WorkflowResult<std::string> editable_domains_snapshot_id(
    std::span<const EditableDomainDef> definitions) {
    try {
        std::vector<Json> rows;
        for (const auto& def : definitions) {
            if (!def.definition) return workflow::failure("missing definition");
            rows.push_back(canonical(authoring::editable_json(def)));
        }
        std::ranges::stable_sort(rows, lapilli::text::JsLess{},
                                 [](const Json& row) { return row.at("name").get<std::string>(); });
        return lapilli::crypto::sha256_hex(lapilli::json::stringify(Json(rows)));
    } catch (const std::exception& ex) {
        return workflow::failure(ex.what(), WorkflowError::Digest);
    }
}
WorkflowResult<DomainDiscoveryGateState> save_gate_a_approval(
    std::string_view repo_root, std::string_view baseline,
    std::span<const EditableDomainDef> definitions) noexcept {
    try {
        auto snapshot = editable_domains_snapshot_id(definitions);
        if (!snapshot) return Unexpected{snapshot.error()};
        const Json row = {
            {"version", 1}, {"baselineSnapshotId", baseline}, {"ontologySnapshotId", *snapshot}};
        const auto path = lapilli::fs::from_utf8(domain_discovery_gate_path(repo_root));
        lapilli::fs::write_file_atomic(path, lapilli::json::stringify(row, 2) + "\n");
        return DomainDiscoveryGateState{std::string{baseline}, std::move(*snapshot)};
    } catch (const std::exception& ex) {
        return workflow::failure(ex.what(), WorkflowError::Io);
    }
}
WorkflowResult<DomainDiscoveryGateState> require_gate_a_approval(std::string_view repo_root,
                                                                 std::string_view dir) noexcept {
    try {
        const auto path = lapilli::fs::from_utf8(domain_discovery_gate_path(repo_root));
        const auto text = lapilli::fs::read_file_or_throw(path, 0x7fffffff);
        const auto row = lapilli::json::parse(lapilli::text::sanitize_utf8(text));
        if (!row.contains("version") || row.at("version") != 1 ||
            !row.contains("baselineSnapshotId") || !row.at("baselineSnapshotId").is_string() ||
            !row.contains("ontologySnapshotId") || !row.at("ontologySnapshotId").is_string())
            return workflow::reject(
                DomainDiscoveryGateError{"gate_a_stale: malformed Gate A state; approve again"});
        const auto definitions = workflow::authored(load_editable_domains(dir));
        if (!definitions) return Unexpected{definitions.error()};
        auto current = editable_domains_snapshot_id(*definitions);
        if (!current) return Unexpected{current.error()};
        if (*current != row.at("ontologySnapshotId").get<std::string>())
            return workflow::reject(
                DomainDiscoveryGateError{"gate_a_stale: the approved ontology changed; review the "
                                         "baseline and approve Gate A again"});
        return DomainDiscoveryGateState{row.at("baselineSnapshotId").get<std::string>(),
                                        std::move(*current)};
    } catch (const std::exception&) {
        return workflow::reject(
            DomainDiscoveryGateError{"gate_a_required: approve the spec-derived domain baseline "
                                     "before orphan investigation"});
    }
}
WorkflowResult<workflow::Names> workflow::targets(std::string_view repo, std::string_view dir,
                                                  std::span<const EditableDomainDef> definitions,
                                                  Names paths) {
    for (const auto& item : definitions) {
        if (!item.definition) return failure("missing definition");
        const auto name = authored(domain_file_name(item.definition->name));
        if (!name) return Unexpected{name.error()};
        paths.push_back(join(dir, *name));
    }
    paths.push_back(domain_discovery_gate_path(repo));
    return paths;
}
} // namespace anatomia::domains
