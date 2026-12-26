#include "domains/program/layer_policy.hpp"

#include "domains/program/support.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <set>

namespace anatomia::domains {
namespace {
using Names = std::vector<std::string>;
Names sorted_keys(const LayerPermissions& allow) {
    Names keys;
    for (const auto& [key, targets] : allow) keys.push_back(key);
    std::ranges::sort(keys, lapilli::text::JsLess{});
    return keys;
}
// Keep the active path for the diagnostic without using recursive calls for long declarations.
std::optional<std::string> cycle(const LayerPermissions& allow) {
    struct Frame {
        std::string name;
        std::size_t next = 0;
    };
    std::map<std::string, std::size_t> open;
    std::set<std::string> done;
    for (const auto& root : sorted_keys(allow)) {
        if (done.contains(root)) continue;
        std::vector<Frame> stack{{root, 0}};
        open[root] = 0;
        while (!stack.empty()) {
            auto& frame = stack.back();
            const auto* edges = allow.get(frame.name);
            if (!edges || frame.next == edges->size()) {
                done.insert(frame.name);
                open.erase(frame.name);
                stack.pop_back();
                continue;
            }
            const auto& target = edges->at(frame.next++);
            if (target == frame.name || done.contains(target)) continue;
            if (const auto pos = open.find(target); pos != open.end()) {
                std::string path;
                for (auto i = pos->second; i < stack.size(); ++i) path += stack.at(i).name + " -> ";
                return path + target;
            }
            open[target] = stack.size();
            stack.push_back({target, 0});
        }
    }
    return {};
}
} // namespace

std::optional<bool> LayerPolicy::allows(std::string_view from, std::string_view to) const {
    if (allow) {
        if (from == to) return true;
        const auto* row = allow->get(std::string{from});
        if (!row) return {};
        return std::ranges::find(*row, to) != row->end();
    }
    const auto left = std::ranges::find(layers, from);
    const auto right = std::ranges::find(layers, to);
    if (source == Source::DeclaredOrder && (left == layers.end() || right == layers.end()))
        return {};
    return (left == layers.end() ? layers.begin() : left) >=
           (right == layers.end() ? layers.begin() : right);
}
LayerPolicy build_layer_policy(const ProgramDomainConfig& config) {
    if (config.allow) {
        LayerPolicy result{LayerPolicy::Source::DeclaredAllow, {}, config.allow};
        if (config.order)
            for (const auto& key : *config.order)
                if (config.allow->has(key)) result.layers.push_back(key);
        for (const auto& key : sorted_keys(*config.allow))
            if (std::ranges::find(result.layers, key) == result.layers.end())
                result.layers.push_back(key);
        return result;
    }
    if (config.order) return {LayerPolicy::Source::DeclaredOrder, *config.order, {}};
    return {LayerPolicy::Source::Builtin, Names(kBuiltinLayers.begin(), kBuiltinLayers.end()), {}};
}
lapilli::OrderedSet<std::string> known_layer_names(std::span<const ProgramLayerRule> rules) {
    lapilli::OrderedSet<std::string> result;
    for (const auto layer : kBuiltinLayers) result.add(std::string{layer});
    for (const auto& rule : rules) result.add(rule.layer);
    return result;
}
ProgramDomainResult<std::monostate> validate_layer_declaration(
    const ProgramDomainConfig& config, std::span<const ProgramLayerRule> rules) {
    const auto known = known_layer_names(rules);
    std::set<std::string> seen;
    if (config.order)
        for (const auto& name : *config.order) {
            if (!known.has(name))
                return program::failure("order references undeclared layer \"" + name + "\"");
            if (!seen.insert(name).second)
                return program::failure("order repeats layer \"" + name + "\"");
        }
    if (!config.allow) return std::monostate{};
    for (const auto& [key, values] : *config.allow) {
        if (!known.has(key))
            return program::failure("allow references undeclared layer \"" + key + "\"");
        for (const auto& value : values)
            if (!known.has(value))
                return program::failure("allow[\"" + key + "\"] references undeclared layer \"" +
                                        value + "\"");
    }
    for (const auto& rule : rules)
        if (!config.allow->has(rule.layer))
            return program::failure("allow is missing declared layer \"" + rule.layer + "\"");
    if (const auto found = cycle(*config.allow))
        return program::failure("allow has a dependency cycle: " + *found);
    return std::monostate{};
}
} // namespace anatomia::domains
