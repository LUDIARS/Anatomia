#include "knowledge/scene/inventory.hpp"

#include "common/js/node_path.hpp"
#include "core/analyze.hpp"
#include "knowledge/base/identity.hpp"
#include "knowledge/derived.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"
#include "screens/types.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <set>

namespace anatomia::knowledge {
namespace {
using Basis = SceneIdentity::Basis;
using Seed = SceneDefinitionSeed;
using Screen = screens::ScreenNode;
using Strings = std::vector<std::string>;
using SortedStrings = std::set<std::string, lapilli::text::JsLess>;
using Entries = std::map<std::string, std::vector<const CodeNode*>>;
constexpr auto kKinds =
    std::to_array<std::string_view>({"page", "view", "panel", "dialog", "menu", "hud", "scene"});
constexpr auto kStacks = std::to_array<std::string_view>({"web", "unity", "native"});

Entries entries_by_file(const core::AnalysisContext& ctx) {
    Entries files;
    for (const auto& [id, node] : ctx.graph.raw().nodes) {
#ifdef _WIN32
        auto path = node_path::win32::relative(ctx.repo_path, node.source_range.file_path);
#else
        auto path = node_path::posix::relative(ctx.repo_path, node.source_range.file_path);
#endif
        if (!path) throw std::invalid_argument(std::string{node_path::to_string(path.error())});
        std::ranges::replace(*path, '\\', '/');
        files[*path].push_back(&node);
    }
    for (auto& [path, items] : files) {
        std::stable_sort(items.begin(), items.end(), [](const auto* lhs, const auto* rhs) {
            const auto left = lhs->source_range.start.line;
            const auto right = rhs->source_range.start.line;
            return left != right ? left < right : detail::precedes_id(lhs->name, rhs->name);
        });
    }
    return files;
}

// Use the first import-qualified match and retain unresolved names as written.
Strings contained_names(const Screen& screen) {
    std::map<std::string, std::string> qualified;
    if (screen.contains_qualified) {
        for (const auto& ref : *screen.contains_qualified) {
            const auto hash = ref.rfind('#');
            qualified.try_emplace(hash == std::string::npos ? ref : ref.substr(hash + 1), ref);
        }
    }
    SortedStrings names;
    for (const auto& name : screen.contains) {
        const auto found = qualified.find(name);
        names.insert(found == qualified.end() ? name : found->second);
    }
    return {names.begin(), names.end()};
}

SceneDefinitionOrigin screen_origin(const Screen& screen) {
    if (screen.stack == screens::ScreenStack::Unity && screen.kind == screens::ScreenKind::Scene)
        return SceneDefinitionOrigin::EngineAsset;
    if (screen.route && !screen.route->empty()) return SceneDefinitionOrigin::Route;
    return SceneDefinitionOrigin::StaticCode;
}

// Combine the original screen fields without collapsing two declarations on one route.
SceneIdentityInput screen_identity(const Screen& screen, bool shared, std::string_view project_id,
                                   SortedStrings& keys) {
    const std::string stack{kStacks.at(static_cast<std::size_t>(screen.stack))};
    const std::string kind{kKinds.at(static_cast<std::size_t>(screen.kind))};
    const auto route = screen.route.value_or("");
    const auto asset =
        screen.stack == screens::ScreenStack::Unity && screen.kind == screens::ScreenKind::Scene;
    SceneIdentityInput input;
    input.project_id = project_id;
    input.source_identity =
        stack + ":" + kind + ":" + (screen.file.empty() ? "<asset>" : screen.file);
    if (asset) input.native_id = screen.route.value_or(screen.name);
    if (!route.empty() && (!shared || !screen.file.empty()))
        input.route_id = shared ? route + "@" + screen.file : route;
    keys = {screen.name, screen.file};
    if (!shared) keys.insert(route);
    if (!screen.file.empty()) {
        auto qualified = screen.file + "#" + screen.name;
        input.qualified_entry = qualified;
        keys.insert(std::move(qualified));
    }
    return input;
}

// Keep shared routes out of the reference keys and qualify their identities by file.
KnowledgeResult<Seed> screen_seed(const Screen& screen, bool shared, std::string_view project_id,
                                  std::string_view revision, const Entries& entries) {
    const std::string stack{kStacks.at(static_cast<std::size_t>(screen.stack))};
    const std::string kind{kKinds.at(static_cast<std::size_t>(screen.kind))};
    const auto route = screen.route.value_or("");
    SortedStrings keys;
    const auto input = screen_identity(screen, shared, project_id, keys);
    auto identity = resolve_scene_identity(input);
    if (!identity) return Unexpected{identity.error()};
    Seed result;
    static_cast<SceneIdentity&>(result) = std::move(*identity);
    result.kind = kind;
    result.label = route.empty() ? screen.name : screen.name + " (" + route + ")";
    result.origin = screen_origin(screen);
    result.source_revision = revision;
    result.source_anchor = {screen.file, screen.line, screen.line, "screen:" + stack,
                            screen.reason};
    const auto it = entries.find(screen.file);
    if (!screen.file.empty() && it != entries.end()) {
        for (const auto* node : it->second) result.entry_anchor_ids.push_back(node->id.value);
    }
    keys.insert(result.native_identity);
    keys.erase("");
    result.reference_keys.assign(keys.begin(), keys.end());
    result.contains_refs = contained_names(screen);
    const SortedStrings transitions(screen.navigates_to.begin(), screen.navigates_to.end());
    result.transition_refs.assign(transitions.begin(), transitions.end());
    return result;
}

void sort_seeds(std::vector<Seed>& seeds) {
    std::stable_sort(seeds.begin(), seeds.end(), [](const auto& a, const auto& b) {
        return detail::precedes_id(a.scene_id, b.scene_id);
    });
}

using UniqueRefs = std::map<std::string, const Seed*>;
// A null index entry marks a name shared by multiple active definitions.
UniqueRefs active_references(std::span<const Seed> inventory) {
    UniqueRefs unique;
    for (const auto& item : inventory) {
        if (item.tombstone) continue;
        for (const auto& key : item.reference_keys) {
            auto [entry, inserted] = unique.try_emplace(key, &item);
            if (!inserted) entry->second = nullptr;
        }
    }
    return unique;
}

// Prefer the native identity, then a reference unique in both inventories.
const Seed* previous_scene(const Seed& seed, std::span<const Seed> previous,
                           const UniqueRefs& before, const UniqueRefs& after) {
    const auto exact = std::ranges::find_if(previous, [&](const Seed& item) {
        return item.origin == seed.origin && item.native_identity == seed.native_identity;
    });
    if (exact != previous.end()) return std::to_address(exact);
    for (const auto& key : seed.reference_keys) {
        const auto old = before.find(key);
        const auto now = after.find(key);
        if (old != before.end() && old->second && now != after.end() && now->second)
            return old->second;
    }
    return nullptr;
}
} // namespace

KnowledgeResult<SceneIdentity> resolve_scene_identity(const SceneIdentityInput& input) {
    const OptionalNullable<std::string> fallback = input.source_identity;
    const std::array candidates = {&input.native_id, &input.explicit_id, &input.route_id,
                                   &input.qualified_entry, &fallback};
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto* value = std::get_if<std::string>(candidates.at(i));
        if (!value) continue;
        const auto name = lapilli::text::js_trim(*value);
        if (name.empty()) continue;
        const auto basis = static_cast<Basis>(i);
        auto id =
            scene_entity_id(input.project_id, std::string{detail::identity_basis_name(basis)} +
                                                  ":" + std::string{name});
        if (!id)
            return detail::knowledge_failure(KnowledgeError::InvalidInput,
                                             std::string{to_string(id.error())});
        return SceneIdentity{std::move(*id), std::string{name}, basis};
    }
    return detail::knowledge_failure(KnowledgeError::InvalidInput, "missing scene identity");
}

// Count routes across the entire inventory before assigning file-qualified identities.
KnowledgeResult<std::vector<Seed>> inventory_screen_scenes(std::string_view project_id,
                                                           const core::AnalysisContext& ctx,
                                                           const screens::ScreenGraph& graph,
                                                           std::string_view source_revision) {
    try {
        std::map<std::string, std::size_t> counts;
        for (const auto& screen : graph.screens)
            if (screen.route) ++counts[*screen.route];
        const auto files = entries_by_file(ctx);
        std::vector<Seed> seeds;
        for (const auto& screen : graph.screens) {
            const bool shared =
                screen.route && !screen.route->empty() && counts.at(*screen.route) > 1;
            auto item = screen_seed(screen, shared, project_id, source_revision, files);
            if (!item) return Unexpected{item.error()};
            seeds.push_back(std::move(*item));
        }
        sort_seeds(seeds);
        return seeds;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Analysis, ex.what());
    }
}

// Carry forward predecessor IDs as aliases and retain removed identities as tombstones.
std::vector<Seed> reconcile_scene_inventory(std::span<const Seed> previous,
                                            std::span<const Seed> current) {
    const auto before = active_references(previous);
    const auto after = active_references(current);
    std::vector<Seed> output{current.begin(), current.end()};
    std::set<std::string> ids;
    std::set<std::pair<SceneDefinitionOrigin, std::string>> natives;
    for (auto& seed : output) {
        ids.insert(seed.scene_id);
        natives.emplace(seed.origin, seed.native_identity);
        const auto* old = previous_scene(seed, previous, before, after);
        if (!old || old->scene_id == seed.scene_id) continue;
        SortedStrings aliases(seed.aliases.begin(), seed.aliases.end());
        aliases.insert(old->scene_id);
        aliases.insert(old->aliases.begin(), old->aliases.end());
        seed.aliases.assign(aliases.begin(), aliases.end());
    }
    for (const auto& old : previous) {
        if (ids.contains(old.scene_id) || natives.contains({old.origin, old.native_identity}))
            continue;
        output.push_back(old);
        output.back().tombstone = true;
    }
    sort_seeds(output);
    return output;
}

std::vector<Seed> inventory_from_manifest(const SceneManifest& manifest) {
    std::vector<Seed> output;
    for (const auto& s : manifest.scenes) {
        output.push_back({{s.id, s.native_identity, s.identity_basis},
                          s.label,
                          s.kind,
                          s.origin,
                          s.source_revision,
                          s.source_anchor,
                          {},
                          s.reference_keys,
                          s.contained_scene_ids,
                          s.transition_scene_ids,
                          s.aliases,
                          s.tombstone});
    }
    return output;
}
} // namespace anatomia::knowledge
