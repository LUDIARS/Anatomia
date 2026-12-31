#include "web_cache/domain_locator_store.hpp"

#include "common/js/text.hpp"
#include "frameworks/scan_text.hpp"
#include "web_cache/files.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>
#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <exception>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <utility>

namespace anatomia::web_cache {
namespace {
namespace path = frameworks::scan::path;
constexpr std::size_t kMaxLimit = 200;
constexpr std::size_t kDefaultLimit = 50;
constexpr std::size_t kKeptGenerations = 2;
constexpr auto kRetention = std::chrono::hours{1};

// Carry a failed query to the public boundary.
class QueryFailure : public std::runtime_error {
public:
    QueryFailure(LocatorErrorCode code, const std::string& message)
        : std::runtime_error(message), code_(code) {}
    [[nodiscard]] LocatorErrorCode code() const noexcept { return code_; }

private:
    LocatorErrorCode code_;
};

[[noreturn]] void prepare_again(std::string_view what) {
    throw QueryFailure(LocatorErrorCode::PrepareRequired,
                       std::string{what} + "; prepare the web cache again");
}

template <class Operation>
LocatorResult<Json> answer(const Operation& operation) {
    try {
        return operation();
    } catch (const QueryFailure& failure) {
        return Unexpected{LocatorError{failure.code(), failure.what()}};
    }
}

std::string root(std::string_view cache_dir) { return path::join(cache_dir, "domain-locator"); }

std::string shard_name(std::string_view layer, std::string_view id) {
    std::string key{layer};
    key += '\0';
    key += id;
    return lapilli::crypto::sha256_hex(key).substr(0, 24) + ".json";
}

// The characters of /[0-9a-f-]/, or without the dash of /[a-f0-9]/.
bool hex_like(std::string_view text, std::size_t length, bool dash) {
    return text.size() == length && std::ranges::all_of(text, [&](char c) {
               return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (dash && c == '-');
           });
}
bool is_generation(std::string_view name) { return hex_like(name, 36, true); }

Json parse_prepared(const std::string& file) {
    auto value = files::read_json(file);
    if (!value) prepare_again("domain locator is missing or corrupt");
    return std::move(*value);
}

const Json* field(const Json& row, std::string_view name) {
    if (!row.is_object()) return nullptr;
    const auto found = row.find(name);
    return found == row.end() ? nullptr : &*found;
}
bool has_string(const Json& row, std::string_view name) {
    const auto* value = field(row, name);
    return value != nullptr && value->is_string();
}
bool has_text(const Json& row, std::string_view name, std::string_view text) {
    const auto* value = field(row, name);
    return value != nullptr && value->is_string() && value->get_ref<const std::string&>() == text;
}
bool has_safe_integer(const Json& row, std::string_view name) {
    const auto* value = field(row, name);
    return value != nullptr && value->is_number() &&
           lapilli::js_math::js_is_safe_integer(lapilli::json::js_number_value(*value));
}

bool is_entry(const Json& row) {
    if (!has_string(row, "id") || !has_string(row, "name") ||
        !has_safe_integer(row, "functionCount"))
        return false;
    if (!has_text(row, "layer", "business") && !has_text(row, "layer", "program")) return false;
    if (!has_string(row, "shard")) return false;
    std::string_view shard = row.at("shard").get_ref<const std::string&>();
    if (!shard.ends_with(".json")) return false;
    shard.remove_suffix(5);
    return hex_like(shard, 24, false);
}

bool is_catalog(const Json& row) {
    const auto* version = field(row, "version");
    const auto* domains = field(row, "domains");
    return version != nullptr && version->is_number() && *version == 1 &&
           has_string(row, "projectId") && has_string(row, "preparedAt") &&
           has_string(row, "fingerprint") && has_text(row, "freshness", "unchecked") &&
           domains != nullptr && domains->is_array() && std::ranges::all_of(*domains, is_entry);
}

bool is_function(const Json& row) {
    const auto* comment = field(row, "comment");
    const auto* refs = field(row, "specRefs");
    return has_string(row, "anchor") && has_string(row, "name") && has_string(row, "path") &&
           has_safe_integer(row, "line") && comment != nullptr &&
           (comment->is_null() || comment->is_string()) && refs != nullptr && refs->is_array() &&
           std::ranges::all_of(*refs, [](const Json& ref) { return ref.is_string(); });
}

// The shard of a catalog entry, checked against the count that the catalog promised.
Json read_functions(const std::string& dir, const Json& domain) {
    auto shard = parse_prepared(path::join(dir, domain.at("shard").get_ref<const std::string&>()));
    const auto* functions = field(shard, "functions");
    if (!has_text(shard, "id", domain.at("id").get_ref<const std::string&>()) ||
        functions == nullptr || !functions->is_array() ||
        Json(functions->size()) != domain.at("functionCount") ||
        !std::ranges::all_of(*functions, is_function))
        prepare_again("invalid domain locator shard");
    return std::move(shard.at("functions"));
}

struct Catalog {
    Json data;
    std::string dir;
};

Catalog read_catalog(std::string_view cache_dir) {
    const auto pointer = parse_prepared(path::join(root(cache_dir), "current.json"));
    if (!has_string(pointer, "generation") ||
        !is_generation(pointer.at("generation").get_ref<const std::string&>()))
        prepare_again("invalid domain locator generation");
    auto dir = path::join(root(cache_dir), pointer.at("generation").get_ref<const std::string&>());
    auto data = parse_prepared(path::join(dir, "catalog.json"));
    if (!is_catalog(data)) prepare_again("invalid domain locator catalog");
    return {std::move(data), std::move(dir)};
}

std::string lower(std::string_view text) {
    auto result = js::to_lower(text);
    return result ? std::move(*result) : std::string{text};
}

Json encode(const DomainFunction& row) {
    return {{"anchor", row.anchor},
            {"name", row.name},
            {"path", row.path},
            {"line", row.line},
            {"comment", row.comment ? Json(*row.comment) : Json(nullptr)},
            {"specRefs", row.spec_refs}};
}

// Keep the active generation and recent predecessors for readers that are already in them.
// Retention is best effort. A failure never affects the completed publication.
void remove_old_generations(const std::string& dir, const std::string& generation) {
    namespace fs = std::filesystem;
    std::error_code error;
    std::vector<std::pair<fs::file_time_type, std::string>> aged;
    for (fs::directory_iterator it(lapilli::fs::from_utf8(dir), error), end; !error && it != end;
         it.increment(error)) {
        auto name = lapilli::fs::to_utf8(it->path().filename());
        if (!is_generation(name)) continue;
        const auto time = fs::last_write_time(it->path(), error);
        if (error) return;
        aged.emplace_back(time, std::move(name));
    }
    if (error) return;
    std::ranges::stable_sort(aged, std::ranges::greater{},
                             [](const auto& row) { return row.first; });
    std::set<std::string> kept{generation};
    for (const auto& [time, name] : std::span{aged}.first(std::min(kKeptGenerations, aged.size())))
        kept.insert(name);
    const auto now = fs::file_time_type::clock::now();
    for (const auto& [time, name] : aged) {
        if (kept.contains(name) || now - time <= kRetention) continue;
        fs::remove_all(lapilli::fs::from_utf8(path::join(dir, name)), error);
        if (error) return;
    }
}

void publish(std::string_view cache_dir, const LocatorStamp& stamp,
             std::span<const LocatedDomain> domains) {
    const auto dir = root(cache_dir);
    const auto generation = files::random_uuid();
    const auto target = path::join(dir, generation);
    files::make_directory(target);
    auto entries = Json::array();
    std::set<std::pair<DomainLayer, std::string>> identities;
    for (const auto& domain : domains) {
        const auto layer = to_string(domain.layer);
        if (!identities.emplace(domain.layer, domain.id).second)
            throw std::runtime_error("duplicate domain locator identity: " + std::string{layer} +
                                     ":" + domain.id);
        const auto shard = shard_name(layer, domain.id);
        auto functions = Json::array();
        for (const auto& row : domain.functions) functions.push_back(encode(row));
        files::write_text(
            path::join(target, shard),
            lapilli::json::stringify({{"id", domain.id}, {"functions", std::move(functions)}}));
        entries.push_back({{"id", domain.id},
                           {"layer", layer},
                           {"name", domain.name},
                           {"functionCount", domain.functions.size()},
                           {"shard", shard}});
    }
    files::write_text(path::join(target, "catalog.json"),
                      lapilli::json::stringify({{"version", 1},
                                                {"projectId", stamp.project_id},
                                                {"fingerprint", stamp.fingerprint},
                                                {"preparedAt", stamp.prepared_at},
                                                {"freshness", "unchecked"},
                                                {"domains", std::move(entries)}}));
    const auto pending = path::join(dir, "current-" + generation + ".json");
    files::write_text(pending, lapilli::json::stringify({{"generation", generation}}));
    files::rename(pending, path::join(dir, "current.json"));
    remove_old_generations(dir, generation);
}

// Merge the clauses of every domain that holds the same occurrence.
void merge(Json& previous, const Json& row) {
    lapilli::OrderedSet<std::string> refs;
    for (const auto* source : {&std::as_const(previous), &row})
        for (const auto& ref : source->at("specRefs")) refs.add(ref.get<std::string>());
    auto sorted = refs.values();
    std::ranges::stable_sort(sorted, lapilli::text::JsLess{});
    previous["specRefs"] = sorted;
    if (previous.at("comment").is_null()) previous["comment"] = row.at("comment");
}

const Json& select_domain(const Json& catalog, const FunctionQuery& query) {
    const Json* selected = nullptr;
    for (const auto& row : catalog.at("domains")) {
        if (!has_text(row, "id", query.domain_id)) continue;
        if (query.layer && !query.layer->empty() && !has_text(row, "layer", *query.layer)) continue;
        if (selected != nullptr)
            throw QueryFailure(LocatorErrorCode::DomainNotFound,
                               "ambiguous domain \"" + query.domain_id + "\"; specify layer");
        selected = &row;
    }
    if (selected == nullptr)
        throw QueryFailure(LocatorErrorCode::DomainNotFound,
                           "unknown domain \"" + query.domain_id + "\"");
    return *selected;
}

std::size_t page_limit(double limit) {
    if (!lapilli::js_math::js_is_safe_integer(limit) || limit <= 0) return kDefaultLimit;
    return static_cast<std::size_t>(std::min(limit, static_cast<double>(kMaxLimit)));
}
std::size_t page_offset(double offset) {
    if (!lapilli::js_math::js_is_safe_integer(offset) || offset < 0) return 0;
    return static_cast<std::size_t>(offset);
}
} // namespace

std::string_view to_string(LocatorErrorCode code) noexcept {
    return code == LocatorErrorCode::DomainNotFound ? "domain-not-found" : "prepare-required";
}

CacheResult<std::monostate> write_domain_locator(std::string_view cache_dir,
                                                 const LocatorStamp& stamp,
                                                 std::span<const LocatedDomain> domains) {
    try {
        publish(cache_dir, stamp, domains);
        return std::monostate{};
    } catch (const std::exception& error) {
        return Unexpected{CacheError{error.what()}};
    }
}

LocatorResult<Json> list_prepared_domains(std::string_view cache_dir) {
    return answer([&] { return read_catalog(cache_dir).data; });
}

LocatorResult<Json> list_prepared_functions(std::string_view cache_dir,
                                            const FunctionQuery& query) {
    return answer([&]() -> Json {
        const auto catalog = read_catalog(cache_dir);
        const auto& domain = select_domain(catalog.data, query);
        auto rows = read_functions(catalog.dir, domain);
        if (query.name && !query.name->empty()) {
            const auto wanted = lower(*query.name);
            auto filtered = Json::array();
            for (auto& row : rows)
                if (lower(row.at("name").get_ref<const std::string&>()).contains(wanted))
                    filtered.push_back(std::move(row));
            rows = std::move(filtered);
        }
        const auto limit = page_limit(query.limit.value_or(static_cast<double>(kDefaultLimit)));
        const auto start = page_offset(query.offset.value_or(0));
        const auto total = rows.size();
        auto page = Json::array();
        for (std::size_t i = start; i < std::min(total, start + limit); ++i)
            page.push_back(std::move(rows.at(i)));
        return {{"domain", domain},
                {"preparedAt", catalog.data.at("preparedAt")},
                {"fingerprint", catalog.data.at("fingerprint")},
                {"freshness", catalog.data.at("freshness")},
                {"total", total},
                {"offset", start},
                {"truncated", total > start + limit},
                {"functions", std::move(page)}};
    });
}

LocatorResult<Json> find_prepared_function(std::string_view cache_dir, std::string_view anchor) {
    return answer([&]() -> Json {
        const auto catalog = read_catalog(cache_dir);
        lapilli::OrderedMap<std::string, Json> domains;
        lapilli::OrderedMap<std::string, Json> locations;
        for (const auto& domain : catalog.data.at("domains")) {
            for (auto& row : read_functions(catalog.dir, domain)) {
                if (!has_text(row, "anchor", anchor)) continue;
                const auto& id = domain.at("id").get_ref<const std::string&>();
                const auto& layer = domain.at("layer").get_ref<const std::string&>();
                domains.set(layer + '\0' + id, {{"id", id}, {"layer", layer}});
                const auto key = row.at("path").get_ref<const std::string&>() + '\0' +
                                 lapilli::json::number_to_js_string(
                                     lapilli::json::js_number_value(row.at("line")));
                if (auto* previous = locations.get(key))
                    merge(*previous, row);
                else
                    locations.set(key, std::move(row));
            }
        }
        const auto values = [](auto& map) {
            auto list = Json::array();
            for (auto& [key, value] : map) list.push_back(std::move(value));
            return list;
        };
        return {{"anchor", anchor},
                {"preparedAt", catalog.data.at("preparedAt")},
                {"fingerprint", catalog.data.at("fingerprint")},
                {"freshness", catalog.data.at("freshness")},
                {"domains", values(domains)},
                {"functions", values(locations)}};
    });
}

} // namespace anatomia::web_cache
