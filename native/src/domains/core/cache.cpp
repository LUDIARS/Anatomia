#include "domains/core/cache.hpp"

#include "cache/store.hpp"
#include "common/js/object.hpp"
#include "domains/core/paths.hpp"

#include <lapilli/crypto.hpp>

#include <array>
namespace anatomia::domains {
namespace {
Json filter_json(const NodeFilter& rule) {
    constexpr std::array<std::string_view, 5> kKinds{"function", "method", "class", "module",
                                                     "file"};
    auto value = Json::object();
    if (rule.kind) value["kind"] = kKinds.at(static_cast<std::size_t>(*rule.kind));
    if (rule.name_pattern) value["namePattern"] = *rule.name_pattern;
    if (rule.signature_shape_pattern)
        value["signatureShapePattern"] = *rule.signature_shape_pattern;
    if (rule.path_pattern) value["pathPattern"] = *rule.path_pattern;
    if (rule.tags) value["tags"] = *rule.tags;
    return value;
}
// Keep source object order and unknown fields in the cache preimage.
Json definition_json(const DomainDef& def) {
    if (def.source_definition) return *def.source_definition;
    Json value = {{"name", def.name}};
    if (def.role) value["role"] = *def.role == DomainRole::Semantic ? "semantic" : "policy";
    value["description"] = def.description;
    value["presetRules"] = Json::array();
    for (const auto& cfg : def.preset_rules)
        value["presetRules"].push_back(Json{{"preset", cfg.preset}, {"params", cfg.params}});
    value["templateRules"] = Json::array();
    constexpr std::array<std::string_view, 4> kLanguages{"cpp", "c_sharp", "typescript", "tsx"};
    for (const auto& rule : def.template_rules) {
        Json row = {{"id", rule.id},
                    {"pattern", rule.pattern},
                    {"metavars", rule.metavars},
                    {"language", kLanguages.at(static_cast<std::size_t>(rule.language))},
                    {"positive", rule.positive}};
        if (rule.description) row["description"] = *rule.description;
        value["templateRules"].push_back(std::move(row));
    }
    if (def.membership) {
        value["membership"] = Json::array();
        for (const auto& rule : *def.membership) value["membership"].push_back(filter_json(rule));
    }
    if (def.card_template) value["cardTemplate"] = *def.card_template;
    js::order_keys(value);
    return value;
}
bool sorts_before(const std::string& lhs, const std::string& rhs) {
    return lapilli::text::js_compare(lhs, rhs) < 0;
}
} // namespace
Expected<std::string, DomainError> hash_ontology(const DomainOntology& ontology) {
    try {
        std::vector<std::string> names;
        for (const auto& [name, def] : ontology.domains) names.push_back(name);
        std::ranges::sort(names, sorts_before);
        std::vector<std::string> entries;
        for (const auto& name : names)
            entries.push_back(
                name + '\0' +
                lapilli::json::stringify(definition_json(*ontology.domains.get(name))));
        return lapilli::crypto::sha256_hex(lapilli::text::js_join(entries, "\n"));
    } catch (const std::exception&) {
        return Unexpected(DomainError::DigestFailed);
    }
}
Expected<std::string, DomainError> detection_cache_key(std::span<const FileNode> files,
                                                       const DomainOntology& ontology,
                                                       std::optional<std::string_view> repo_root) {
    const auto hash = hash_ontology(ontology);
    if (!hash) return hash;
    try {
        std::vector<std::string> stamps;
        for (const auto& file : files) {
            const auto path = repo_root && !repo_root->empty()
                                  ? paths::relative_path(file.path, *repo_root)
                                  : paths::forward_slashes(file.path);
            stamps.push_back(path + '\0' + file.content_hash.value_or(file.hash.value_or("")));
        }
        std::ranges::sort(stamps, sorts_before);
        return cache::versioned_key(
            lapilli::crypto::sha256_hex(lapilli::text::js_join(stamps, "\n")), *hash,
            kDetectionCacheVersion);
    } catch (const std::exception&) {
        return Unexpected(DomainError::DigestFailed);
    }
}
} // namespace anatomia::domains
