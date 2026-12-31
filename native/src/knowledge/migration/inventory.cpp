#include "knowledge/migration/inventory.hpp"

#include "domains/authoring/document.hpp"
#include "domains/retune/types.hpp"
#include "integral/scene.hpp"
#include "knowledge/canonical_json.hpp"
#include "knowledge/manifest.hpp"
#include "knowledge/persistence.hpp"
#include "project/types.hpp"
#include "screens/types.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace anatomia::knowledge {
namespace {
namespace fs = std::filesystem;
using lapilli::fs::from_utf8;
using lapilli::fs::to_utf8;
using Inventory = LegacyInventoryData;
using Kind = LegacyArtifactKind;
using Strings = std::vector<std::string>;
using Codes = LegacyMigrationConflict::Code;
using Taxonomy = domains::retune::Taxonomy;
constexpr auto kNames = std::to_array<std::string_view>(
    {"editable-domain", "domain-def", "taxonomy", "screens", "manual-scenes"});
std::string name(Kind kind) { return std::string{kNames.at(static_cast<std::size_t>(kind))}; }
LegacyArtifactInventory artifact(Kind kind, const std::string& path,
                                 const std::optional<std::string>& text, std::size_t count) {
    LegacyArtifactInventory result{kind, path, text.has_value(), count, {}};
    if (text) result.content_hash = detail::sha256_digest(*text);
    return result;
}
std::string relative_path(const fs::path& root, const fs::path& file, std::string_view error) {
    const auto path = file.lexically_normal().lexically_relative(root);
    auto text = to_utf8(path);
    if (path.empty() || path == "." || text.starts_with("..") || path.is_absolute())
        throw std::invalid_argument(std::string{error});
    std::ranges::replace(text, '\\', '/');
    return text;
}
std::string repository_path(const fs::path& root, const fs::path& file) {
    return relative_path(root, file, "legacy artifact path escapes project root");
}
void domain_file(Inventory& inventory, const std::string& text, const std::string& path) {
    try {
        auto rows = detail::manifest_json(text);
        if (!rows.is_array()) rows = Json::array({rows});
        for (const auto& row : rows) {
            const auto item = domains::authoring::decode_document(row, true);
            if (!item) throw std::invalid_argument(item.error().message);
            inventory.domains.push_back({item->definition, path});
        }
    } catch (const std::exception& error) {
        inventory.conflicts.push_back({Codes::InvalidArtifact, path, error.what()});
    }
}
void domain_dir(Inventory& inventory, const fs::path& root, Kind kind, const fs::path& directory) {
    const auto path = repository_path(root, directory);
    std::error_code ec;
    const fs::directory_iterator files{directory, ec};
    if (ec == std::errc::no_such_file_or_directory) {
        inventory.artifacts.push_back(artifact(kind, path, {}, 0));
        return;
    }
    if (ec) throw fs::filesystem_error("read", directory, ec);
    Strings names;
    for (const auto& entry : files) names.push_back(to_utf8(entry.path().filename()));
    std::ranges::sort(names, lapilli::text::JsLess{});
    const auto before = inventory.domains.size();
    std::string combined;
    bool first = true;
    for (const auto& file : names) {
        const auto full = directory / from_utf8(file);
        const auto display = repository_path(root, full);
        if (file.ends_with(".js") || file.ends_with(".mjs"))
            inventory.conflicts.push_back(
                {Codes::InvalidArtifact, display,
                 "executable DomainDef is inventoried but never executed by migration"});
        if (!file.ends_with(".json")) continue;
        const auto text =
            lapilli::text::sanitize_utf8(lapilli::fs::read_file_or_throw(full, 0x7fffffff));
        if (!first) combined += '\n';
        combined += text;
        first = false;
        domain_file(inventory, text, display);
    }
    inventory.artifacts.push_back(
        artifact(kind, path, combined, inventory.domains.size() - before));
}
std::size_t count_of(const Json& field) {
    const auto number = field.get<double>();
    if (number <= 0 || !std::isfinite(number) ||
        number >= static_cast<double>(std::numeric_limits<std::size_t>::max()))
        return 0;
    return static_cast<std::size_t>(number);
}
void require_array(const Json& row, std::string_view key) {
    if (!row.at(key).is_array()) throw std::invalid_argument("expected array");
}
Taxonomy taxonomy(const Json& row) {
    if (row.at("version") != 1) throw std::invalid_argument("invalid version");
    Taxonomy result;
    result.project = row.at("project").get<std::string>();
    result.iterations = count_of(row.at("iterations"));
    require_array(row, "domains");
    for (const auto& item : row.at("domains")) {
        domains::retune::DomainPlan domain{
            item.at("name").get<std::string>(), item.at("description").get<std::string>(), {}};
        require_array(item, "modules");
        for (const auto& module : item.at("modules")) {
            domains::retune::ModulePlan entry{module.at("name").get<std::string>(),
                                              module.at("description").get<std::string>(),
                                              module.at("paths").get<Strings>(),
                                              {}};
            if (module.contains("names")) entry.names = module.at("names").get<Strings>();
            domain.modules.push_back(std::move(entry));
        }
        result.domains.push_back(std::move(domain));
    }
    if (row.contains("unassigned")) {
        const auto& item = row.at("unassigned");
        if (item.contains("count") && item.at("count").is_number() && item.contains("sample") &&
            item.at("sample").is_array())
            result.unassigned =
                Taxonomy::Unassigned{count_of(item.at("count")), item.at("sample").get<Strings>()};
    }
    return result;
}
// Legacy inventory counts screens regardless of the detector's current enum vocabulary.
screens::ScreenGraph screen_graph(const Json& row) {
    constexpr auto kKinds = std::to_array<std::string_view>(
        {"page", "view", "panel", "dialog", "menu", "hud", "scene"});
    constexpr auto kStacks = std::to_array<std::string_view>({"web", "unity", "native"});
    screens::ScreenGraph graph;
    const auto& summary = row.at("summary");
    if (!summary.is_object()) throw std::invalid_argument("invalid summary");
    if (summary.contains("total") && summary.at("total").is_number())
        graph.summary.total = count_of(summary.at("total"));
    if (summary.contains("edges") && summary.at("edges").is_number())
        graph.summary.edges = count_of(summary.at("edges"));
    for (const auto key : {"byKind", "byStack"}) {
        if (!summary.contains(key) || !summary.at(key).is_object()) continue;
        auto& counts =
            std::string_view{key} == "byKind" ? graph.summary.by_kind : graph.summary.by_stack;
        for (const auto& [label, value] : summary.at(key).items())
            if (value.is_number()) counts.set(label, count_of(value));
    }
    require_array(row, "screens");
    for (const auto& item : row.at("screens")) {
        const auto kind = std::ranges::find(kKinds, item.at("kind").get<std::string>());
        const auto stack = std::ranges::find(kStacks, item.at("stack").get<std::string>());
        screens::ScreenNode screen{item.at("name").get<std::string>(),
                                   item.at("file").get<std::string>(),
                                   count_of(item.at("line")),
                                   static_cast<screens::ScreenKind>(kind - kKinds.begin()),
                                   static_cast<screens::ScreenStack>(stack - kStacks.begin()),
                                   {},
                                   item.at("contains").get<Strings>(),
                                   {},
                                   item.at("navigatesTo").get<Strings>(),
                                   item.at("reason").get<std::string>(),
                                   item.at("domains").get<Strings>()};
        if (item.contains("route") && item.at("route").is_string())
            screen.route = detail::optional_text(item, "route");
        if (item.contains("containsQualified") && item.at("containsQualified").is_array())
            screen.contains_qualified = item.at("containsQualified").get<Strings>();
        graph.screens.push_back(std::move(screen));
    }
    return graph;
}
std::size_t decode_data(Inventory& data, Kind kind, const Json& row) {
    if (kind == Kind::Taxonomy) {
        data.taxonomy = std::make_shared<Taxonomy>(taxonomy(row));
        return data.taxonomy->domains.size();
    }
    if (kind == Kind::Screens) {
        data.screens = std::make_shared<screens::ScreenGraph>(screen_graph(row));
        return data.screens->screens.size();
    }
    if (!row.is_object()) throw std::invalid_argument("invalid scenes");
    if (!row.contains("scenes")) return 0;
    require_array(row, "scenes");
    std::vector<integral::SceneRef> scenes;
    for (const auto& item : row.at("scenes"))
        scenes.push_back({item.at("id").get<std::string>(), detail::optional_text(item, "label"),
                          item.at("domains").get<Strings>()});
    data.manual_scenes = std::move(scenes);
    return data.manual_scenes.size();
}
void collect(Inventory& inventory, Kind kind, const fs::path& root,
             const std::string& project_name) {
    const auto dir = root / "spec/data";
    const auto suffix = kind == Kind::ManualScenes ? "scenes" : name(kind);
    const auto file = (dir / from_utf8(project_name + "." + suffix + ".json")).lexically_normal();
    relative_path(dir, file, "project name is not safe for legacy artifact lookup");
    const auto display = repository_path(root, file);
    auto bytes = detail::read_optional(file);
    std::size_t count = 0;
    if (bytes) {
        *bytes = lapilli::text::sanitize_utf8(*bytes);
        try {
            const auto row = detail::manifest_json(*bytes);
            try {
                count = decode_data(inventory, kind, row);
            } catch (const std::exception&) {
                throw std::invalid_argument("invalid " + name(kind) + " shape");
            }
        } catch (const std::exception& error) {
            inventory.conflicts.push_back({Codes::InvalidArtifact, display, error.what()});
        }
    }
    inventory.artifacts.push_back(artifact(kind, display, bytes, count));
}
} // namespace
KnowledgeResult<LegacyInventoryData> inventory_legacy_knowledge(
    const project::Project& project) noexcept {
    try {
        const auto root = fs::absolute(from_utf8(project.root_path)).lexically_normal();
        Inventory result;
        domain_dir(result, root, Kind::EditableDomain, root / ".anatomia/domains");
        domain_dir(result, root, Kind::DomainDef, root / "spec/data/ontology");
        for (const auto kind : {Kind::Taxonomy, Kind::Screens, Kind::ManualScenes})
            collect(result, kind, root, project.name);
        return result;
    } catch (const std::invalid_argument& ex) {
        return detail::knowledge_failure(KnowledgeError::InvalidInput, ex.what());
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
KnowledgeResult<std::string> legacy_inventory_fingerprint(
    std::span<const LegacyArtifactInventory> inventory) {
    try {
        auto rows = Json::array();
        for (const auto& item : inventory)
            rows.push_back(
                {{"kind", name(item.kind)},
                 {"path", item.path},
                 {"exists", item.exists},
                 {"recordCount", item.record_count},
                 {"contentHash", item.content_hash ? Json(*item.content_hash) : Json(nullptr)}});
        const auto bytes = canonical_json(rows);
        if (!bytes) return Unexpected{bytes.error()};
        return detail::sha256_digest(*bytes);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Digest, ex.what());
    }
}
} // namespace anatomia::knowledge
