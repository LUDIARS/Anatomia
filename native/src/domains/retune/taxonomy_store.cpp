#include "domains/retune/taxonomy_store.hpp"

#include "domains/core/assignment.hpp"
#include "domains/retune/artifacts.hpp"

#include <lapilli/json.hpp>

#include <algorithm>
#include <exception>
#include <utility>

namespace anatomia::domains::retune {
namespace {
using Strings = std::vector<std::string>;

std::optional<std::string> select_file(const Strings& names,
                                       std::optional<std::string_view> preferred) {
    constexpr std::string_view kSuffix = ".taxonomy.json";
    if (preferred) {
        const auto file = std::string(*preferred) + std::string(kSuffix);
        if (std::ranges::find(names, file) != names.end()) return file;
    }
    for (const auto& name : names) {
        if (name.ends_with(kSuffix)) return name;
    }
    return std::nullopt;
}

std::optional<RetuneDiagnostic> invalid_domain(const Json& domains) {
    for (const auto& row : domains) {
        if (!row.contains("name") || !row.at("name").is_string())
            return RetuneDiagnostic{RetuneError::InvalidTaxonomy,
                                    "invalid taxonomy domain: expected a string name"};
        const auto valid =
            assert_domain_definition_name(row.at("name").get_ref<const std::string&>());
        if (!valid) return RetuneDiagnostic{RetuneError::InvalidTaxonomy, valid.error().message};
    }
    return std::nullopt;
}

DomainPlan decode_domain(const Json& input) {
    DomainPlan domain{input.at("name"), input.value("description", ""), {}};
    if (!input.contains("modules")) return domain;
    for (const auto& m : input.at("modules")) {
        ModulePlan module{m.at("name"), m.value("description", ""), m.at("paths"), std::nullopt};
        if (m.contains("names") && !m.at("names").is_null())
            module.names = m.at("names").get<Strings>();
        domain.modules.push_back(std::move(module));
    }
    return domain;
}

Json encode_domain(const DomainPlan& domain) {
    auto modules = Json::array();
    for (const auto& module : domain.modules) {
        Json item{
            {"name", module.name}, {"description", module.description}, {"paths", module.paths}};
        if (module.names) item["names"] = *module.names;
        modules.push_back(std::move(item));
    }
    return {{"name", domain.name},
            {"description", domain.description},
            {"modules", std::move(modules)}};
}

} // namespace

Json detail::encode_taxonomy(const Taxonomy& taxonomy) {
    auto domains = Json::array();
    for (const auto& domain : taxonomy.domains) domains.push_back(encode_domain(domain));
    Json doc{{"version", Taxonomy::kVersion},
             {"project", taxonomy.project},
             {"iterations", taxonomy.iterations},
             {"domains", std::move(domains)}};
    if (taxonomy.unassigned)
        doc["unassigned"] = {{"count", taxonomy.unassigned->count},
                             {"sample", taxonomy.unassigned->sample}};
    return doc;
}

namespace {
std::optional<Json> parse_document(std::string_view repo,
                                   std::optional<std::string_view> preferred) {
    const auto dir = detail::directory(repo, "spec/data");
    const auto file = select_file(detail::entries(dir), preferred);
    if (!file) return std::nullopt;
    const auto text = detail::read(detail::child(dir, *file));
    if (!text || text->starts_with("\xef\xbb\xbf")) return std::nullopt;
    auto doc = lapilli::json::parse(*text);
    if (!doc.contains("domains") || !doc.at("domains").is_array()) return std::nullopt;
    return doc;
}
} // namespace

// Invalid names are diagnostics for authoritative reads, even if another field is malformed.
Expected<std::optional<Taxonomy>, RetuneDiagnostic> detail::read_taxonomy(
    std::string_view repo, std::optional<std::string_view> preferred) noexcept {
    try {
        const auto document = parse_document(repo, preferred);
        if (!document) return std::optional<Taxonomy>{};
        const auto& doc = *document;
        const auto invalid = invalid_domain(doc.at("domains"));
        if (invalid) return Unexpected(*invalid);
        Taxonomy result;
        result.project = doc.value("project", "");
        if (doc.contains("iterations")) result.iterations = count_field(doc, "iterations");
        for (const auto& row : doc.at("domains")) result.domains.push_back(decode_domain(row));
        if (doc.contains("unassigned") && !doc.at("unassigned").is_null()) {
            const auto& missing = doc.at("unassigned");
            result.unassigned =
                Taxonomy::Unassigned{count_field(missing, "count"), missing.at("sample")};
        }
        return std::optional(std::move(result));
    } catch (const std::exception&) {
        return std::optional<Taxonomy>{};
    }
}

Expected<std::optional<Taxonomy>, RetuneDiagnostic> load_taxonomy(
    std::string_view repo_path, std::string_view project) noexcept {
    return detail::read_taxonomy(repo_path, project);
}

Expected<std::optional<Json>, RetuneDiagnostic> load_taxonomy_document(
    std::string_view repo_path, std::string_view project) noexcept {
    try {
        auto document = parse_document(repo_path, project);
        if (document)
            if (const auto invalid = invalid_domain(document->at("domains")))
                return Unexpected(*invalid);
        return document;
    } catch (const std::exception&) {
        return std::optional<Json>{};
    }
}

Expected<RegisterResult, RetuneDiagnostic> save_taxonomy(std::string_view repo_path,
                                                         const Taxonomy& taxonomy) {
    return register_taxonomy(repo_path, taxonomy);
}

} // namespace anatomia::domains::retune
