#include "domains/retune/steps.hpp"

#include "common/environment.hpp"
#include "domains/core/error.hpp"
#include "domains/retune/taxonomy_ops.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::domains::retune {
namespace {

using lapilli::json::number_to_js_string;

// Array elements follow String(array), including empty fields for null.
std::string as_string(const Json& value) {
    if (value.is_string()) return value.get<std::string>();
    if (value.is_object()) return "[object Object]";
    if (value.is_number()) return number_to_js_string(lapilli::json::js_number_value(value));
    if (!value.is_array()) return lapilli::json::stringify(value);
    std::vector<std::string> parts;
    for (const auto& item : value) parts.push_back(item.is_null() ? "" : as_string(item));
    return lapilli::text::js_join(parts, ",");
}

std::string field(const Json& object, std::string_view key,
                  std::string_view fallback = std::string_view{}) {
    const auto it = object.find(key);
    return it == object.end() || it->is_null() ? std::string(fallback) : as_string(*it);
}

std::vector<Json> items(const Json& object, std::string_view key) {
    const auto it = object.find(key);
    return it == object.end() ? std::vector<Json>{} : as_array(*it);
}

std::vector<std::string> module_names(const Json& row) {
    std::vector<std::string> names;
    for (const auto& module : items(row, "modules")) names.push_back(as_string(module));
    return names;
}

std::string normalize_dir(std::string path) {
    std::ranges::replace(path, '\\', '/');
    return path;
}

double environment_number(const char* key, double fallback) {
    const auto raw = anatomia::read_environment_variable(key);
    return raw ? lapilli::js_math::js_to_number(*raw) : fallback;
}

bool valid_name(const Json& row, std::string_view key) {
    const auto value = row.find(key);
    return value == row.end() || value->is_null() || value->is_string();
}

bool omitted_module(const Json& row) {
    const auto value = row.find("module");
    if (value == row.end() || value->is_null()) return true;
    if (value->is_boolean()) return !value->get<bool>();
    if (value->is_number()) return lapilli::json::js_number_value(*value) == 0;
    return value->is_string() && value->get_ref<const std::string&>().empty();
}

// Only values passed to kebab() require strings. Descriptions and directory lists use String().
bool valid_names(const Json& row, std::string_view property) {
    if (property == "domains") {
        if (!valid_name(row, "name")) return false;
        for (const auto& hint : items(row, "moduleHints")) {
            if (!valid_name(hint, "name")) return false;
        }
        return true;
    }
    if (property == "subdomains") return valid_name(row, "name");
    if (!valid_name(row, "domain")) return false;
    if (property == "merges") return valid_name(row, "into");
    if (property == "assignments" && omitted_module(row)) return true;
    return valid_name(row, "module");
}

// Decode the entire list before mutating the taxonomy, including later merge instructions.
Expected<std::vector<Json>, RetuneDiagnostic> response(const LLMClient& llm,
                                                       std::string_view prompt,
                                                       std::string_view property) {
    const auto data = call_llm_json(llm, prompt);
    if (!data) return Unexpected(data.error());
    if (data->is_null()) {
        return Unexpected(RetuneDiagnostic{
            RetuneError::InvalidJson,
            "Cannot read properties of null (reading '" + std::string(property) + "')"});
    }
    auto rows = items(*data, property);
    for (const auto& row : rows) {
        if (!valid_names(row, property)) {
            return Unexpected(RetuneDiagnostic{RetuneError::InvalidJson,
                                               R"((name ?? "").normalize is not a function)"});
        }
    }
    return rows;
}

} // namespace

double max_modules_per_domain() { return environment_number("RETUNE_MAX_MODULES_PER_DOMAIN", 6); }

double min_nodes_per_module() { return environment_number("RETUNE_MIN_NODES_PER_MODULE", 3); }

Expected<DomainStep, RetuneDiagnostic> step1_domains(const LLMClient& llm, std::string_view project,
                                                     std::string_view purpose,
                                                     std::span<const std::string> spec_headings,
                                                     std::span<const DirStat> dirs,
                                                     std::span<const std::string> screens) {
    const auto data =
        response(llm, step1_prompt(project, purpose, spec_headings, dirs, screens), "domains");
    if (!data) return Unexpected(data.error());
    DomainStep result;
    std::size_t hints = 0;
    for (const auto& row : *data) {
        auto& domain = result.skeleton.emplace_back();
        domain.name = kebab(field(row, "name"));
        domain.description = field(row, "description");
        for (const auto& module : items(row, "moduleHints")) {
            domain.module_hints.push_back(
                {kebab(field(module, "name")), field(module, "description")});
            ++hints;
        }
    }
    result.log = {1, "目的+specからドメイン/大モジュールを決定", true,
                  std::to_string(result.skeleton.size()) + " domains, " + std::to_string(hints) +
                      " module hints",
                  std::nullopt};
    return result;
}

Expected<AssignmentStep, RetuneDiagnostic> step2_assign(const LLMClient& llm,
                                                        std::span<const DomainSkeleton> skeleton,
                                                        std::span<const DirStat> dirs) {
    const auto data = response(llm, step2_prompt(skeleton, dirs), "assignments");
    if (!data) return Unexpected(data.error());
    AssignmentStep result;
    std::size_t assigned = 0;
    for (const auto& row : *data) {
        auto& assignment = result.assignments.emplace_back();
        assignment.dir = normalize_dir(field(row, "dir"));
        assignment.domain = kebab(field(row, "domain"));
        if (!omitted_module(row)) {
            assignment.module = kebab(field(row, "module"));
            ++assigned;
        }
        const auto confidence = row.find("confidence");
        if (confidence != row.end() && confidence->is_number())
            assignment.confidence = lapilli::json::js_number_value(*confidence);
    }
    result.log = {2, "大きいノードをドメイン/モジュールに関連付け", true,
                  std::to_string(assigned) + "/" + std::to_string(dirs.size()) + " dirs assigned",
                  std::nullopt};
    return result;
}

// Use the last proposal for each directory while iterating the original directory order.
Assembly assemble_from_assignments(std::string_view project,
                                   std::span<const DomainSkeleton> skeleton,
                                   std::span<const Assignment> assignments,
                                   std::span<const DirStat> dirs) {
    Assembly output{.taxonomy = empty_taxonomy(project), .leftovers = {}, .low_confidence = {}};
    lapilli::OrderedMap<std::string, std::string> descriptions;
    lapilli::OrderedMap<std::string, std::string> hints;
    lapilli::OrderedMap<std::string, const Assignment*> by_dir;
    for (const auto& domain : skeleton) {
        descriptions.set(domain.name, domain.description);
        for (const auto& hint : domain.module_hints)
            hints.set(domain.name + "/" + hint.name, hint.description);
    }
    for (const auto& row : assignments) by_dir.set(row.dir, &row);
    constexpr double kLowConfidence = 0.5;
    for (const auto& dir : dirs) {
        const auto* row = by_dir.get_copy(dir.dir).value_or(nullptr);
        if (!row || row->module.empty() || row->domain.empty() || !descriptions.has(row->domain)) {
            output.leftovers.push_back(dir);
            continue;
        }
        const auto key = row->domain + "/" + row->module;
        auto& domain =
            find_or_create_domain(output.taxonomy, row->domain, *descriptions.get(row->domain));
        auto& module =
            find_or_create_module(domain, row->module, hints.get_copy(key).value_or(row->module));
        add_dir(module, dir.dir);
        if (kLowConfidence > row->confidence) {
            output.low_confidence.push_back(dir.dir + " → " + key + " (conf " +
                                            number_to_js_string(row->confidence) + ")");
        }
    }
    return output;
}

Expected<GroupStep, RetuneDiagnostic> step3_group(const LLMClient& llm,
                                                  std::span<const DomainSkeleton> skeleton,
                                                  std::span<const DirStat> leftovers) {
    if (leftovers.empty())
        return GroupStep{{}, {3, "小ノードのグループ化", false, "no leftovers", std::nullopt}};
    const auto data = response(llm, step3_prompt(skeleton, leftovers), "groups");
    if (!data) return Unexpected(data.error());
    GroupStep result;
    std::size_t covered = 0;
    for (const auto& row : *data) {
        auto& group = result.groups.emplace_back();
        group.domain = kebab(field(row, "domain", "misc"));
        group.module = kebab(field(row, "module"));
        group.description = field(row, "description");
        for (const auto& dir : items(row, "dirs"))
            group.dirs.push_back(normalize_dir(as_string(dir)));
        covered += group.dirs.size();
    }
    result.log = {3, "結合できない小ノードを新モジュールにグループ化", true,
                  std::to_string(result.groups.size()) + " new groups covering " +
                      std::to_string(covered) + " dirs",
                  std::nullopt};
    return result;
}

lapilli::OrderedSet<std::string> apply_groups(Taxonomy& taxonomy,
                                              std::span<const LeftoverGroup> groups) {
    lapilli::OrderedSet<std::string> covered;
    for (const auto& group : groups) {
        if (group.module.empty()) continue;
        auto& domain = find_or_create_domain(taxonomy, group.domain.empty() ? "misc" : group.domain,
                                             group.description);
        auto& module = find_or_create_module(domain, group.module, group.description);
        for (const auto& dir : group.dirs) {
            add_dir(module, dir);
            covered.add(dir);
        }
    }
    return covered;
}

Expected<StepLog, RetuneDiagnostic> step5_split(const LLMClient& llm, Taxonomy& taxonomy,
                                                double max_modules,
                                                const DomainReviewSummary* review) {
    // Snapshot before a split replaces elements of the source vector.
    std::vector<DomainPlan> oversized;
    for (const auto& domain : taxonomy.domains) {
        if (static_cast<double>(domain.modules.size()) > max_modules) oversized.push_back(domain);
    }
    std::size_t splits = 0;
    for (const auto& domain : oversized) {
        const auto data = response(llm, step5_prompt(domain, review), "subdomains");
        if (!data) return Unexpected(data.error());
        std::vector<DomainPartition> parts;
        for (const auto& row : *data) {
            parts.push_back(
                {kebab(field(row, "name")), field(row, "description"), module_names(row)});
        }
        if (parts.size() >= 2 && split_domain(taxonomy, domain.name, parts)) ++splits;
    }
    return StepLog{5, "モジュール過多ドメインを分割", !oversized.empty(),
                   oversized.empty()
                       ? "no domain over " + number_to_js_string(max_modules) + " modules"
                       : "split " + std::to_string(splits) + "/" +
                             std::to_string(oversized.size()) + " oversized domains",
                   std::nullopt};
}

// Count owners before selecting small modules, including modules with no owners.
Expected<StepLog, RetuneDiagnostic> step6_merge(const LLMClient& llm, Taxonomy& taxonomy,
                                                std::span<const NodeSummary> nodes,
                                                double min_nodes,
                                                const DomainReviewSummary* review) {
    const auto counts = module_node_counts(taxonomy, nodes);
    if (!counts) return Unexpected(counts.error());
    std::vector<SmallModule> small;
    for (const auto& domain : taxonomy.domains) {
        for (const auto& module : domain.modules) {
            const auto count = counts->get_copy(domain.name + "/" + module.name).value_or(0);
            if (static_cast<double>(count) < min_nodes)
                small.push_back({module.name, domain.name, count, module.description});
        }
    }
    if (small.size() < 2) {
        return StepLog{6, "小モジュールの統合", false,
                       std::to_string(small.size()) + " tiny modules (<" +
                           number_to_js_string(min_nodes) + " fns); nothing to merge",
                       std::nullopt};
    }
    const auto data = response(llm, step6_prompt(small, review), "merges");
    if (!data) return Unexpected(data.error());
    std::size_t applied = 0;
    for (const auto& row : *data) {
        const auto names = module_names(row);
        if (names.size() >= 2 &&
            merge_modules(taxonomy, kebab(field(row, "domain")), kebab(field(row, "into")),
                          field(row, "description"), names))
            ++applied;
    }
    return StepLog{6, "多すぎる小モジュールを統合", true,
                   std::to_string(small.size()) + " tiny modules; applied " +
                       std::to_string(applied) + " merges",
                   std::nullopt};
}

} // namespace anatomia::domains::retune
