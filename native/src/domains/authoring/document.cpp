#include "domains/authoring/document.hpp"

#include "domains/core/assignment.hpp"

#include <algorithm>
#include <chrono>
#include <iomanip>
#include <sstream>

namespace anatomia::domains {
std::string_view to_string(AuthoringError error) noexcept {
    constexpr auto kNames = std::to_array<std::string_view>(
        {"InvalidName", "InvalidInput", "DuplicateDefinition", "Io", "Digest", "Model", "Cache"});
    const auto index = static_cast<std::size_t>(error);
    return index < kNames.size() ? kNames[index] : "Unknown";
}
namespace authoring {
Unexpected<AuthoringFailure> failure(AuthoringError code, std::string message) {
    return Unexpected{AuthoringFailure{code, std::move(message)}};
}
std::string timestamp() {
    using namespace std::chrono;
    const auto now = floor<milliseconds>(system_clock::now());
    const auto day = floor<days>(now);
    const year_month_day date{day};
    const hh_mm_ss time{now - day};
    std::ostringstream text;
    text << std::setfill('0') << std::setw(4) << static_cast<int>(date.year()) << '-'
         << std::setw(2) << static_cast<unsigned>(date.month()) << '-' << std::setw(2)
         << static_cast<unsigned>(date.day()) << 'T' << std::setw(2) << time.hours().count() << ':'
         << std::setw(2) << time.minutes().count() << ':' << std::setw(2) << time.seconds().count()
         << '.' << std::setw(3) << time.subseconds().count() << 'Z';
    return text.str();
}
namespace {
using Strings = std::vector<std::string>;
constexpr auto kSources =
    std::to_array<std::string_view>({"spec-draft", "manual", "reconstructed"});
constexpr auto kLangs = std::to_array<std::string_view>({"cpp", "c_sharp", "typescript", "tsx"});
constexpr auto kKinds =
    std::to_array<std::string_view>({"function", "method", "class", "module", "file"});

template <class T = std::string>
std::optional<T> field(const Json& row, std::string_view key) {
    if (!row.contains(key)) return {};
    try {
        return row.at(key).get<T>();
    } catch (const Json::exception&) {
        return {};
    }
}
void decode_rules(const Json& row, DomainDef& def) {
    for (const auto& item : row.at("presetRules")) {
        if (!item.is_object()) continue;
        def.preset_rules.push_back(
            {field(item, "preset").value_or(""), item.value("params", Json::object())});
    }
    for (const auto& item : row.at("templateRules")) {
        const auto lang = std::ranges::find(kLangs, field(item, "language").value_or(""));
        if (lang == kLangs.end()) continue;
        def.template_rules.push_back(
            {field(item, "id").value_or(""), field(item, "pattern").value_or(""),
             field<Strings>(item, "metavars").value_or(Strings{}),
             static_cast<Lang>(lang - kLangs.begin()),
             field<bool>(item, "positive").value_or(false), field(item, "description")});
    }
    if (!row.contains("membership") || !row.at("membership").is_array()) return;
    def.membership.emplace();
    for (const auto& item : row.at("membership")) {
        NodeFilter filter;
        const auto kind = std::ranges::find(kKinds, field(item, "kind").value_or(""));
        if (kind != kKinds.end()) filter.kind = static_cast<NodeKind>(kind - kKinds.begin());
        filter.name_pattern = field(item, "namePattern");
        filter.path_pattern = field(item, "pathPattern");
        filter.signature_shape_pattern = field(item, "signatureShapePattern");
        filter.tags = field<Strings>(item, "tags");
        def.membership->push_back(std::move(filter));
    }
}
void decode_metadata(const Json& row, EditableDomainDef& editable) {
    const auto source = std::ranges::find(kSources, field(row, "source").value_or("manual"));
    editable.source = source == kSources.end()
                          ? DomainSource::Manual
                          : static_cast<DomainSource>(source - kSources.begin());
    if (const auto locks = field<Strings>(row, "lockedFields")) {
        editable.locked_fields.emplace();
        for (const auto& name : *locks) {
            if (name == "*") editable.locked_fields->emplace_back(AllFields{});
            const auto pos = std::ranges::find(kFieldNames, name);
            if (pos != kFieldNames.end())
                editable.locked_fields->emplace_back(
                    static_cast<LockableField>(pos - kFieldNames.begin()));
        }
    }
    editable.mechanics = field<Strings>(row, "mechanics");
    editable.spec_refs = field<Strings>(row, "specRefs");
    editable.rationale = field(row, "rationale");
    editable.updated_at = field(row, "updatedAt");
}
Json membership_record(const NodeFilter& filter) {
    auto row = Json::object();
    if (filter.kind) row["kind"] = kKinds.at(static_cast<std::size_t>(*filter.kind));
    if (filter.path_pattern) row["pathPattern"] = *filter.path_pattern;
    if (filter.name_pattern) row["namePattern"] = *filter.name_pattern;
    if (filter.signature_shape_pattern)
        row["signatureShapePattern"] = *filter.signature_shape_pattern;
    if (filter.tags) row["tags"] = *filter.tags;
    return row;
}
} // namespace
AuthoringResult<EditableDomainDef> decode_document(const Json& row, bool legacy) {
    const auto name = field(row, "name");
    const auto description = field(row, "description");
    if (!name || !description || !row.contains("presetRules") ||
        !row.at("presetRules").is_array() || !row.contains("templateRules") ||
        !row.at("templateRules").is_array())
        return failure(AuthoringError::InvalidInput, "not a DomainDef");
    if (!legacy) {
        if (row.contains("role") && row.at("role") != "policy" && row.at("role") != "semantic")
            return failure(AuthoringError::InvalidInput, "invalid domain role");
        const auto checked = assert_domain_definition_name(*name);
        if (!checked) return failure(AuthoringError::InvalidName, checked.error().message);
    }
    auto def = std::make_shared<DomainDef>();
    def->name = *name;
    def->description = *description;
    def->source_definition = row;
    def->card_template = field(row, "cardTemplate");
    if (const auto role = field(row, "role"))
        def->role = *role == "policy" ? DomainRole::Policy : DomainRole::Semantic;
    decode_rules(row, *def);
    EditableDomainDef result;
    result.definition = std::move(def);
    decode_metadata(row, result);
    return result;
}
Json definition_json(const DomainDef& def) {
    Json row = def.source_definition.value_or(Json::object());
    row["name"] = def.name;
    row["description"] = def.description;
    if (def.role) row["role"] = *def.role == DomainRole::Policy ? "policy" : "semantic";
    if (!row.contains("presetRules")) {
        row["presetRules"] = Json::array();
        for (const auto& preset : def.preset_rules)
            row["presetRules"].push_back({{"preset", preset.preset}, {"params", preset.params}});
    }
    if (!row.contains("templateRules")) {
        row["templateRules"] = Json::array();
        for (const auto& item : def.template_rules) {
            Json value = {{"id", item.id},
                          {"pattern", item.pattern},
                          {"metavars", item.metavars},
                          {"language", kLangs.at(static_cast<std::size_t>(item.language))},
                          {"positive", item.positive}};
            if (item.description) value["description"] = *item.description;
            row["templateRules"].push_back(std::move(value));
        }
    }
    if (def.card_template) row["cardTemplate"] = *def.card_template;
    if (def.membership && !row.contains("membership")) {
        row["membership"] = Json::array();
        for (const auto& filter : *def.membership)
            row["membership"].push_back(membership_record(filter));
    }
    return row;
}
Json editable_json(const EditableDomainDef& def) {
    auto row = definition_json(*def.definition);
    row["source"] = kSources.at(static_cast<std::size_t>(def.source));
    if (def.locked_fields) {
        row["lockedFields"] = Json::array();
        for (const auto& lock : *def.locked_fields) {
            const auto* key = std::get_if<LockableField>(&lock);
            row["lockedFields"].push_back(key ? kFieldNames.at(static_cast<std::size_t>(*key))
                                              : "*");
        }
    }
    if (def.mechanics) row["mechanics"] = *def.mechanics;
    if (def.spec_refs) row["specRefs"] = *def.spec_refs;
    if (def.rationale) row["rationale"] = *def.rationale;
    if (def.updated_at) row["updatedAt"] = *def.updated_at;
    return row;
}
} // namespace authoring
} // namespace anatomia::domains
