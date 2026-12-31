#include "modules/build.hpp"

#include "common/js/text.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <numeric>
#include <set>

namespace anatomia::modules {
namespace {
std::string directory(const std::string& file) {
    auto slash = file.rfind('/');
    return slash == std::string::npos ? "." : file.substr(0, slash);
}
std::string last(const std::string& path) {
    auto slash = path.rfind('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
std::string stem(const std::string& path) {
    auto name = last(path);
    const auto dot = name.rfind('.');
    if (dot > 0 && dot != std::string::npos) name.resize(dot);
    auto lower = js::to_lower(name);
    return lower ? std::move(*lower) : name;
}
std::string common_directory(const std::vector<std::string>& files) {
    if (files.empty()) return ".";
    auto shared = lapilli::text::split(directory(files.front()), '/');
    for (const auto& file : files) {
        const auto parts = lapilli::text::split(directory(file), '/');
        const auto common = std::ranges::mismatch(shared, parts);
        shared.erase(common.in1, shared.end());
    }
    const auto path = lapilli::text::js_join(shared, "/");
    return path.empty() ? "." : path;
}
using Groups = lapilli::OrderedMap<std::string, ModuleUnit>;

std::size_t root(std::vector<std::size_t>& parents, std::size_t i) {
    while (parents.at(i) != i) {
        parents.at(i) = parents.at(parents.at(i));
        i = parents.at(i);
    }
    return i;
}

// Unite same-named classes only when file stems connect them, including transitive links.
void combine(const std::vector<const ModuleUnit*>& bucket, Groups& result) {
    if (bucket.size() == 1) {
        result.set(bucket.front()->id, *bucket.front());
        return;
    }
    std::vector<std::size_t> parents(bucket.size());
    std::iota(parents.begin(), parents.end(), std::size_t{0});
    std::map<std::string, std::size_t> seen;
    for (std::size_t i = 0; i < bucket.size(); ++i) {
        for (const auto& file : bucket.at(i)->files) {
            const auto [other, fresh] = seen.emplace(stem(file), i);
            if (!fresh) parents.at(root(parents, other->second)) = root(parents, i);
        }
    }
    lapilli::OrderedMap<std::size_t, ModuleUnit> components;
    for (std::size_t i = 0; i < bucket.size(); ++i) {
        const auto key = root(parents, i);
        const auto& unit = *bucket.at(i);
        auto* group = components.get(key);
        if (!group)
            components.set(key, unit);
        else {
            group->anchors.insert(group->anchors.end(), unit.anchors.begin(), unit.anchors.end());
            group->files.insert(group->files.end(), unit.files.begin(), unit.files.end());
        }
    }
    for (auto& [key, group] : components) {
        group.id = common_directory(group.files) + "#" + group.label;
        result.set(group.id, group);
    }
}
Groups merged(const Groups& groups) {
    Groups result;
    lapilli::OrderedMap<std::string, std::vector<const ModuleUnit*>> buckets;
    for (const auto& [id, group] : groups) {
        if (group.kind == ModuleGranularity::Dir)
            result.set(id, group);
        else if (auto* bucket = buckets.get(group.label))
            bucket->push_back(&group);
        else
            buckets.set(group.label, {&group});
    }
    for (const auto& [label, bucket] : buckets) combine(bucket, result);
    return result;
}
} // namespace

std::vector<ModuleUnit> build_modules(std::span<const FunctionNode> functions,
                                      ModuleGranularity granularity) {
    Groups groups;
    for (const auto& fn : functions) {
        if (!fn.id || fn.id->value.empty()) continue;
        auto path = fn.source_range.file_path;
        std::ranges::replace(path, '\\', '/');
        auto dir = directory(path);
        const bool is_class = granularity == ModuleGranularity::Class && fn.enclosing_type &&
                              !fn.enclosing_type->empty();
        const auto id = is_class ? dir + "#" + *fn.enclosing_type : dir;
        if (!groups.has(id)) {
            groups.set(id, {id,
                            is_class ? ModuleGranularity::Class : ModuleGranularity::Dir,
                            is_class ? *fn.enclosing_type : last(dir),
                            {},
                            {}});
        }
        auto* group = groups.get(id);
        group->anchors.push_back(*fn.id);
        group->files.push_back(std::move(path));
    }
    if (granularity == ModuleGranularity::Class) groups = merged(groups);
    std::vector<ModuleUnit> out;
    for (auto& [id, group] : groups) {
        std::ranges::sort(group.anchors, lapilli::text::JsLess{}, &AnchorId::value);
        group.anchors.erase(std::ranges::unique(group.anchors).begin(), group.anchors.end());
        std::ranges::sort(group.files, lapilli::text::JsLess{});
        group.files.erase(std::ranges::unique(group.files).begin(), group.files.end());
        out.push_back(std::move(group));
    }
    std::ranges::sort(out, lapilli::text::JsLess{}, &ModuleUnit::id);
    return out;
}

ModuleIndex module_index(std::span<const ModuleUnit> modules) {
    ModuleIndex index;
    for (const auto& unit : modules) {
        for (const auto& anchor : unit.anchors) index.set(anchor, unit.id);
    }
    return index;
}
} // namespace anatomia::modules
