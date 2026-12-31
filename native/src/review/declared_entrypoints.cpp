// @spec Declared entry points in review
#include "review/declared_entrypoints.hpp"

#include "entrypoints/config.hpp"
#include "frameworks/scan_text.hpp"

#include <set>
#include <string>

namespace anatomia::review {
namespace {
constexpr std::string_view kFactorySuffix = "()";

bool named(const std::optional<std::string>& type) { return type && !type->empty(); }

// Included by some rule and excluded by none.
Expected<bool, entrypoints::EntryPointFailure> is_declared(
    const entrypoints::EntryPointConfig& config, const entrypoints::EntryPointSymbol& symbol) {
    const auto any = [&](const auto& rules) -> Expected<bool, entrypoints::EntryPointFailure> {
        for (const auto& rule : rules) {
            const auto match = entrypoints::rule_matches(rule, symbol);
            if (!match || *match) return match;
        }
        return false;
    };
    const auto included = any(config.include);
    if (!included || !*included) return included;
    const auto excluded = any(config.exclude);
    if (!excluded) return excluded;
    return !*excluded;
}
} // namespace

ReviewResult<lapilli::OrderedSet<AnchorId>> declared_entrypoint_anchors(
    std::string_view repo_path, std::span<const FunctionNode> functions,
    const entrypoints::EntryPointConfig& config) {
    lapilli::OrderedSet<AnchorId> declared;
    if (config.include.empty()) return declared;
    const auto path_of = [&](const FunctionNode& fn) {
        return frameworks::scan::relative(repo_path, fn.source_range.file_path);
    };
    const auto has_id = [](const FunctionNode& fn) { return fn.id && !fn.id->value.empty(); };
    // The members of a factory's returned object belong to the factory's contract.
    std::set<std::string> factories;
    for (const auto& fn : functions) {
        if (!has_id(fn)) continue;
        const auto path = path_of(fn);
        const auto match =
            is_declared(config, {.anchor = *fn.id, .name = fn.name, .path = path, .line = 0});
        if (!match) return Unexpected{ReviewFailure{ReviewError::Input, match.error().message}};
        if (!*match) continue;
        declared.add(*fn.id);
        if (!named(fn.enclosing_type))
            factories.insert(path + "#" + fn.name + std::string{kFactorySuffix});
    }
    for (const auto& fn : functions) {
        if (!has_id(fn) || !fn.enclosing_type || !fn.enclosing_type->ends_with(kFactorySuffix))
            continue;
        if (factories.contains(path_of(fn) + "#" + *fn.enclosing_type)) declared.add(*fn.id);
    }
    return declared;
}

ReviewResult<lapilli::OrderedSet<AnchorId>> load_declared_entrypoints(
    std::string_view repo_path, std::span<const FunctionNode> functions) {
    const auto loaded = entrypoints::load_entry_point_config(repo_path);
    if (!loaded) return Unexpected{ReviewFailure{ReviewError::Input, loaded.error().message}};
    return declared_entrypoint_anchors(repo_path, functions, loaded->config);
}
} // namespace anatomia::review
