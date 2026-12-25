// @spec builtin ポリシーは opt-in（既定 none）
#include "domains/core/presets.hpp"

#include "domains/core/parameters.hpp"

#include <algorithm>
#include <array>
namespace anatomia::domains {
namespace {
using parameters::optional_value;
using Result = Expected<Predicate, DomainDiagnostic>;
NodeFilter node_filter(const std::string& pattern, MatchBy by) {
    NodeFilter result;
    if (by == MatchBy::Path)
        result.path_pattern = pattern;
    else
        result.name_pattern = pattern;
    return result;
}
Predicate all_of(std::vector<Predicate> children) {
    if (children.size() == 1) return std::move(children.front());
    return Predicate{Predicate::And{std::move(children)}};
}
std::optional<EdgeKind> edge_kind(const Json& data) {
    constexpr std::array<std::string_view, 7> kKinds{"calls",      "depends",   "reads",   "writes",
                                                     "implements", "overrides", "includes"};
    if (!data.contains("kind") || data.at("kind").is_null()) return {};
    const auto match = std::ranges::find(kKinds, data.at("kind").get<std::string>());
    if (match == kKinds.end()) throw std::invalid_argument("invalid edge kind");
    return static_cast<EdgeKind>(match - kKinds.begin());
}
enum class Factory { Layers, State, Forbidden, Coupling, Cycle, Hot };
// Convert named JSON parameters to the typed factory for each preset.
template <Factory Preset>
Result create_predicate(const Json& data) noexcept {
    try {
        const auto by =
            data.contains("by") && data.at("by") == "path" ? MatchBy::Path : MatchBy::Name;
        const auto string = [&](std::string_view name) {
            return data.at(name).get_ref<const std::string&>();
        };
        if constexpr (Preset == Factory::Layers)
            return layer_dependency_direction({data.at("layers").get<std::vector<std::string>>(),
                                               edge_kind(data).value_or(EdgeKind::Calls), by});
        if constexpr (Preset == Factory::State)
            return state_access_path({string("statePattern"), string("allowedCallerPattern")});
        if constexpr (Preset == Factory::Forbidden)
            return forbidden_call({string("callerPattern"), string("calleePattern"),
                                   edge_kind(data).value_or(EdgeKind::Calls), by});
        if constexpr (Preset == Factory::Coupling)
            return coupling_cap({string("targetPattern"), optional_value<double>(data, "maxFanIn"),
                                 optional_value<double>(data, "maxFanOut"), edge_kind(data), by});
        if constexpr (Preset == Factory::Cycle)
            return no_cycle(
                {optional_value<std::string>(data, "scopePattern"), edge_kind(data), by});
        return hot_path_no_alloc({string("hotPathTag"), string("allocTag")});
    } catch (const std::exception& error) {
        return Unexpected(DomainDiagnostic{DomainError::InvalidPreset, error.what()});
    }
}
} // namespace
Predicate layer_dependency_direction(const LayerDependencyDirectionParams& params) {
    std::vector<Predicate> children;
    for (std::size_t i = 0; i < params.layers.size(); ++i)
        for (std::size_t j = i + 1; j < params.layers.size(); ++j)
            children.push_back(
                forbidden_call({params.layers[i], params.layers[j], params.kind, params.by}));
    return all_of(std::move(children));
}
Predicate state_access_path(const StateAccessPathParams& params) {
    return forbidden_call(
        {"^(?!.*(?:" + params.allowed_caller_pattern + ")).*$", params.state_pattern});
}
Predicate forbidden_call(const ForbiddenCallParams& params) {
    return Predicate{Predicate::EdgeForbidden{node_filter(params.caller_pattern, params.by),
                                              node_filter(params.callee_pattern, params.by),
                                              params.kind}};
}
Result coupling_cap(const CouplingCapParams& params) {
    const auto target = node_filter(params.target_pattern, params.by);
    std::vector<Predicate> children;
    if (params.max_fan_in)
        children.push_back({Predicate::FanInCap{target, *params.max_fan_in, params.kind}});
    if (params.max_fan_out)
        children.push_back({Predicate::FanOutCap{target, *params.max_fan_out, params.kind}});
    if (children.empty())
        return Unexpected(
            DomainDiagnostic{DomainError::InvalidPreset,
                             "couplingCap: specify at least one of maxFanIn / maxFanOut"});
    return all_of(std::move(children));
}
Predicate no_cycle(const NoCycleParams& params) {
    NodeFilter scope;
    if (params.scope_pattern && !params.scope_pattern->empty())
        scope = node_filter(*params.scope_pattern, params.by);
    return Predicate{Predicate::NoCycle{std::move(scope), params.kind}};
}
Predicate hot_path_no_alloc(const HotPathNoAllocParams& params) {
    NodeFilter from;
    NodeFilter to;
    from.tags = std::vector{params.hot_path_tag};
    to.tags = std::vector{params.alloc_tag};
    return Predicate{Predicate::EdgeForbidden{std::move(from), std::move(to), EdgeKind::Calls}};
}
const lapilli::OrderedMap<PresetId, PresetFactory> preset_factories{
    {"layerDependencyDirection", create_predicate<Factory::Layers>},
    {"stateAccessPath", create_predicate<Factory::State>},
    {"forbiddenCall", create_predicate<Factory::Forbidden>},
    {"couplingCap", create_predicate<Factory::Coupling>},
    {"noCycle", create_predicate<Factory::Cycle>},
    {"hotPathNoAlloc", create_predicate<Factory::Hot>}};
Result build_preset_predicate(std::string_view preset, const Json& params) noexcept {
    const auto* factory = preset_factories.get(std::string(preset));
    if (!factory)
        return Unexpected(
            DomainDiagnostic{DomainError::InvalidPreset, "unknown preset: " + std::string(preset)});
    return (*factory)(params);
}
} // namespace anatomia::domains
