#include "domains/retune/taxonomy_ops.hpp"

#include "common/js/text.hpp"
#include "domains/retune/grouping.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

namespace anatomia::domains::retune {

std::string escape_regex(std::string_view text) {
    constexpr std::string_view kSpecial = ".*+?^${}()|[]\\";
    std::string escaped;
    for (const char ch : text) {
        if (kSpecial.find(ch) != std::string_view::npos) escaped += '\\';
        escaped += ch;
    }
    return escaped;
}

std::string path_pattern_for_dir(std::string_view dir) {
    std::string path(dir);
    std::ranges::replace(path, '\\', '/');
    while (path.ends_with('/')) path.pop_back();
    return "(^|/)" + escape_regex(path) + "/[^/]+$";
}

// Compatibility decomposition precedes case folding and collapsing non-ASCII runs.
std::string kebab(std::string_view name) {
    const auto normalized = js::normalize_nfkd(name);
    if (!normalized) return "unnamed";
    const auto lowered = js::to_lower(*normalized);
    if (!lowered) return "unnamed";
    std::string id;
    bool separator = false;
    for (const char ch : *lowered) {
        if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
            if (separator) id += '-';
            id += ch;
            separator = false;
        } else {
            separator = !id.empty();
        }
    }
    return id.empty() ? "unnamed" : id;
}

Taxonomy empty_taxonomy(std::string_view project) {
    return Taxonomy{.project = std::string(project), .domains = {}, .unassigned = std::nullopt};
}

DomainPlan& find_or_create_domain(Taxonomy& taxonomy, std::string_view name,
                                  std::string_view description) {
    const auto id = kebab(name);
    const auto it = std::ranges::find(taxonomy.domains, id, &DomainPlan::name);
    if (it != taxonomy.domains.end()) return *it;
    return taxonomy.domains.emplace_back(
        DomainPlan{.name = id,
                   .description = description.empty() ? id : std::string(description),
                   .modules = {}});
}

ModulePlan& find_or_create_module(DomainPlan& domain, std::string_view name,
                                  std::string_view description) {
    const auto id = kebab(name);
    const auto it = std::ranges::find(domain.modules, id, &ModulePlan::name);
    if (it != domain.modules.end()) return *it;
    return domain.modules.emplace_back(
        ModulePlan{.name = id,
                   .description = description.empty() ? id : std::string(description),
                   .paths = {},
                   .names = std::nullopt});
}

void add_dir(ModulePlan& module, std::string_view dir) {
    auto pattern = path_pattern_for_dir(dir);
    if (std::ranges::find(module.paths, pattern) == module.paths.end())
        module.paths.push_back(std::move(pattern));
}

// A domain and module together identify the bucket. Empty input performs no lookup.
Expected<lapilli::OrderedMap<std::string, std::size_t>, RetuneDiagnostic> module_node_counts(
    const Taxonomy& taxonomy, std::span<const NodeSummary> nodes) {
    lapilli::OrderedMap<std::string, std::size_t> counts;
    for (const auto& node : nodes) {
        const auto assignment = assign_node_to_module(taxonomy, node.rel_path, node.name);
        if (!assignment) return Unexpected(assignment.error());
        if (!*assignment) continue;
        const auto key = (*assignment)->domain + "/" + (*assignment)->module;
        if (auto* count = counts.get(key))
            ++*count;
        else
            counts.set(key, 1);
    }
    return counts;
}

std::optional<ModuleMatchView> find_module(Taxonomy& taxonomy, std::string_view module_name) {
    const auto id = kebab(module_name);
    for (auto& domain : taxonomy.domains) {
        const auto it = std::ranges::find(domain.modules, id, &ModulePlan::name);
        if (it != domain.modules.end()) return ModuleMatchView{domain, *it};
    }
    return std::nullopt;
}

bool split_domain(Taxonomy& taxonomy, std::string_view domain_name,
                  std::span<const DomainPartition> partition) {
    auto original = std::ranges::find(taxonomy.domains, kebab(domain_name), &DomainPlan::name);
    if (original == taxonomy.domains.end() || partition.empty()) return false;
    lapilli::OrderedMap<std::string, const ModulePlan*> by_id;
    for (const auto& module : original->modules) by_id.set(module.name, &module);

    lapilli::OrderedSet<std::string> taken;
    std::vector<DomainPlan> parts;
    for (const auto& part : partition) {
        auto& dest = parts.emplace_back();
        dest.name = kebab(part.name);
        dest.description = part.description.empty() ? part.name : part.description;
        for (const auto& name : part.modules) {
            const auto* entry = by_id.get(kebab(name));
            if (entry && !taken.has((*entry)->name)) {
                dest.modules.push_back(**entry);
                taken.add((*entry)->name);
            }
        }
    }
    // The first proposed group receives omitted modules before empty groups are dropped.
    for (const auto& module : original->modules) {
        if (!taken.has(module.name)) parts.front().modules.push_back(module);
    }
    std::erase_if(parts, [](const auto& part) {
        // A suggestion with no real modules cannot replace the original domain.
        return part.modules.empty();
    });
    const auto next = taxonomy.domains.erase(original);
    taxonomy.domains.insert(next, std::make_move_iterator(parts.begin()),
                            std::make_move_iterator(parts.end()));
    return true;
}

bool merge_modules(Taxonomy& taxonomy, std::string_view domain_name, std::string_view into,
                   std::string_view description, std::span<const std::string> module_names) {
    auto domain = std::ranges::find(taxonomy.domains, kebab(domain_name), &DomainPlan::name);
    if (domain == taxonomy.domains.end()) return false;
    lapilli::OrderedSet<std::string> ids;
    for (const auto& name : module_names) ids.add(kebab(name));
    const auto selected = [&ids](const ModulePlan& module) {
        // Selection uses canonical ids, independently of the proposed merge order.
        return ids.has(module.name);
    };
    if (std::ranges::count_if(domain->modules, selected) < 2) return false;

    ModulePlan target{.name = kebab(into),
                      .description = std::string(description.empty() ? into : description),
                      .paths = {},
                      .names = std::nullopt};
    lapilli::OrderedSet<std::string> paths;
    for (const auto& module : domain->modules) {
        if (!selected(module)) continue;
        for (const auto& path : module.paths) paths.add(path);
        if (module.names && !module.names->empty()) {
            if (!target.names) target.names.emplace();
            target.names->insert(target.names->end(), module.names->begin(), module.names->end());
        }
    }
    target.paths.assign(paths.begin(), paths.end());
    std::erase_if(domain->modules, selected);
    domain->modules.push_back(std::move(target));
    return true;
}

} // namespace anatomia::domains::retune
