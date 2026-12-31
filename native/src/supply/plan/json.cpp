#include "supply/plan/json.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <string_view>

namespace anatomia::supply {
namespace {
using lapilli::Json;
using Strings = std::vector<std::string>;

Json nullable(const std::optional<std::string>& value) { return value ? Json(*value) : Json(); }

template <class T, class Encode>
Json rows(const std::vector<T>& values, const Encode& encode) {
    auto out = Json::array();
    for (const auto& value : values) out.push_back(encode(value));
    return out;
}

Json encode(const PlanItem& item) {
    Json out{{"id", item.id},
             {"dependsOn", item.depends_on},
             {"uxCritical", item.ux_critical},
             {"repo", item.repo},
             {"domain", item.domain},
             {"status", item.status == PlanStatus::New ? "new" : "existing"},
             {"responsibility", item.responsibility},
             {"plannedPaths", item.planned_paths},
             {"ownedPathPatterns", item.owned_path_patterns},
             {"neededTypes", item.needed_types},
             {"layer", nullable(item.layer)}};
    if (item.new_domain)
        out["newDomain"] = {{"name", item.new_domain->name},
                            {"description", item.new_domain->description},
                            {"membership", rows(item.new_domain->membership, [](const auto& row) {
                                 return Json{{"pathPattern", row.path_pattern}};
                             })}};
    out["dataDefs"] = rows(item.data_defs, [](const PlanDataDef& def) {
        return Json{{"kind", def.kind == PlanDataDef::Kind::Type ? "type" : "function"},
                    {"name", def.name},
                    {"path", def.path}};
    });
    out["duplicates"] = rows(item.duplicates, [](const PlanDuplicate& entry) {
        return Json{{"name", entry.name}, {"path", entry.path}, {"score", entry.score}};
    });
    out["exemplar"] = nullptr;
    if (const auto& exemplar = item.exemplar)
        out["exemplar"] = {{"anchor", nullable(exemplar->anchor)},
                           {"name", exemplar->name},
                           {"path", exemplar->path},
                           {"layer", nullable(exemplar->layer)},
                           {"references", exemplar->references}};
    return out;
}

// Any mismatch ends the decoding. Unknown fields are ignored.
struct Mismatch : std::runtime_error {
    Mismatch() : std::runtime_error("plan") {}
};
void expect(bool condition) {
    if (!condition) throw Mismatch{};
}
const Json& at(const Json& row, const char* key) {
    expect(row.is_object());
    const auto found = row.find(key);
    expect(found != row.end());
    return *found;
}
std::string text(const Json& row, const char* key) {
    const auto& value = at(row, key);
    expect(value.is_string());
    return value.get<std::string>();
}
std::optional<std::string> optional_text(const Json& row, const char* key) {
    if (at(row, key).is_null()) return std::nullopt;
    return text(row, key);
}
double number(const Json& row, const char* key) {
    const auto& value = at(row, key);
    expect(value.is_number() && std::isfinite(value.get<double>()));
    return value.get<double>();
}
const Json& list(const Json& row, const char* key) {
    const auto& value = at(row, key);
    expect(value.is_array());
    return value;
}
Strings strings(const Json& row, const char* key) {
    Strings out;
    for (const auto& value : list(row, key)) {
        expect(value.is_string());
        out.push_back(value.get<std::string>());
    }
    return out;
}
// Select the enumerator whose spelling the field has.
template <class T>
T choice(const Json& row, const char* key, std::string_view first, T one, std::string_view second,
         T two) {
    const auto value = text(row, key);
    expect(value == first || value == second);
    return value == first ? one : two;
}

PlanExemplar decode_exemplar(const Json& row) {
    PlanExemplar out;
    out.anchor = optional_text(row, "anchor");
    out.name = text(row, "name");
    out.path = text(row, "path");
    out.layer = optional_text(row, "layer");
    const auto references = number(row, "references");
    out.references = references > 0 ? static_cast<std::size_t>(references) : 0;
    return out;
}

PlanNewDomain decode_new_domain(const Json& row) {
    PlanNewDomain out{text(row, "name"), text(row, "description"), {}};
    for (const auto& entry : list(row, "membership"))
        out.membership.push_back({text(entry, "pathPattern")});
    return out;
}

PlanItem decode_item(const Json& row) {
    PlanItem out;
    out.id = text(row, "id");
    expect(!out.id.empty());
    out.depends_on = strings(row, "dependsOn");
    const auto& critical = at(row, "uxCritical");
    expect(critical.is_boolean());
    out.ux_critical = critical.get<bool>();
    out.repo = text(row, "repo");
    out.domain = text(row, "domain");
    out.responsibility = text(row, "responsibility");
    out.status = choice(row, "status", "existing", PlanStatus::Existing, "new", PlanStatus::New);
    out.planned_paths = strings(row, "plannedPaths");
    out.owned_path_patterns = strings(row, "ownedPathPatterns");
    out.needed_types = strings(row, "neededTypes");
    out.layer = optional_text(row, "layer");
    for (const auto& def : list(row, "dataDefs"))
        out.data_defs.push_back({choice(def, "kind", "type", PlanDataDef::Kind::Type, "function",
                                        PlanDataDef::Kind::Function),
                                 text(def, "name"), text(def, "path")});
    for (const auto& entry : list(row, "duplicates"))
        out.duplicates.push_back(
            {text(entry, "name"), text(entry, "path"), number(entry, "score")});
    if (!at(row, "exemplar").is_null()) out.exemplar = decode_exemplar(row.at("exemplar"));
    if (row.contains("newDomain")) out.new_domain = decode_new_domain(row.at("newDomain"));
    return out;
}

// Every reference has to resolve, or the plan is not one that can be acted on.
void check_references(const Plan& plan) {
    if (plan.stored_for_repo) expect(std::ranges::contains(plan.repos, *plan.stored_for_repo));
    std::set<std::string> ids;
    for (const auto& item : plan.items) {
        expect(std::ranges::contains(plan.repos, item.repo));
        expect(ids.insert(item.id).second);
    }
    for (const auto& item : plan.items)
        for (const auto& id : item.depends_on) expect(ids.contains(id));
    for (const auto& warning : plan.layer_warnings)
        expect(ids.contains(warning.from_item_id) && ids.contains(warning.to_item_id));
}

Plan decode(const Json& value) {
    expect(text(value, "version") == kPlanVersion);
    Plan out;
    out.task = text(value, "task");
    out.task_hash = text(value, "taskHash");
    constexpr std::size_t kHashLength = 16;
    expect(out.task_hash.size() == kHashLength &&
           out.task_hash.find_first_not_of("0123456789abcdef") == std::string::npos);
    out.generated_at = text(value, "generatedAt");
    out.repos = strings(value, "repos");
    out.questions = strings(value, "questions");
    out.notes = strings(value, "notes");
    if (value.contains("storedForRepo")) out.stored_for_repo = text(value, "storedForRepo");
    out.source =
        choice(value, "source", "llm", PlanSource::Llm, "deterministic", PlanSource::Deterministic);
    for (const auto& row : list(value, "items")) out.items.push_back(decode_item(row));
    for (const auto& row : list(value, "unresolved"))
        out.unresolved.push_back({text(row, "repo"), text(row, "subject"), text(row, "reason")});
    for (const auto& row : list(value, "layerWarnings"))
        out.layer_warnings.push_back({text(row, "fromItemId"), text(row, "toItemId"),
                                      text(row, "fromLayer"), text(row, "toLayer"),
                                      text(row, "reason")});
    check_references(out);
    return out;
}
} // namespace

Json encode_plan(const Plan& plan) {
    Json out{{"version", kPlanVersion},
             {"task", plan.task},
             {"taskHash", plan.task_hash},
             {"generatedAt", plan.generated_at},
             {"repos", plan.repos},
             {"source", plan.source == PlanSource::Llm ? "llm" : "deterministic"},
             {"items", rows(plan.items, encode)},
             {"unresolved", rows(plan.unresolved,
                                 [](const PlanUnresolved& entry) {
                                     return Json{{"repo", entry.repo},
                                                 {"subject", entry.subject},
                                                 {"reason", entry.reason}};
                                 })},
             {"questions", plan.questions},
             {"notes", plan.notes},
             {"layerWarnings", rows(plan.layer_warnings, [](const PlanLayerWarning& warning) {
                  return Json{{"fromItemId", warning.from_item_id},
                              {"toItemId", warning.to_item_id},
                              {"fromLayer", warning.from_layer},
                              {"toLayer", warning.to_layer},
                              {"reason", warning.reason}};
              })}};
    if (plan.stored_for_repo) out["storedForRepo"] = *plan.stored_for_repo;
    return out;
}

std::optional<Plan> decode_plan(const Json& value) {
    try {
        return decode(value);
    } catch (const Mismatch&) {
        return std::nullopt;
    }
}
} // namespace anatomia::supply
