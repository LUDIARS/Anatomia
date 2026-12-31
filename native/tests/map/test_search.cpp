#include "map/bundle.hpp"
#include "map/format.hpp"
#include "map/search.hpp"
#include "map/sources.hpp"
#include "supply/plan/hints.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace anatomia::tests::map_search {
namespace {
using lapilli::Json;
using Strings = std::vector<std::string>;
using Hits = std::vector<map::DomainMapHit>;
using Sources = std::vector<map::MapProjectSource>;
constexpr std::string_view kRoot = "native/tests/golden/03/map/";

// Check the actual signatures used by supply/plan/hints, including default arguments.
static_assert(std::is_same_v<decltype(supply::PlanMapHints::hits), std::shared_ptr<const Hits>>);
static_assert(std::is_same_v<decltype(supply::CollectMapHintsOptions::bundle),
                             const map::LoadBundleOptions*>);
static_assert(std::is_same_v<decltype(map::load_domain_map_bundle(std::declval<Sources&>())),
                             map::MapResult<map::DomainMapBundle>>);
static_assert(std::is_same_v<
              decltype(map::search_domain_map(std::declval<const map::DomainMapIndex&>(), "task")),
              map::MapResult<Hits>>);

Json read(const std::string& rel) {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw(
        std::string(kRoot) + rel, lapilli::json::JsonLimits{}.max_bytes));
}
template <class T>
T take(map::MapResult<T> result) {
    if (!result) throw lapilli::test::Failure(result.error().message);
    return std::move(result).value();
}

// Capture only the *input layer's* tokens. The map implementation must derive
// every index key, posting, matched term, score and result independently.
map::Tokenizer node_tokens(const Json& data) {
    std::map<map::TextKey, Strings> tokens;
    for (const auto& row : data.at("tokenInputs"))
        tokens.emplace(map::TextKey{row.at(0).get<std::string>()}, row.at(1).get<Strings>());
    return [tokens = std::move(tokens)](std::string_view text) {
        const auto it = tokens.find({std::string(text)});
        if (it == tokens.end())
            throw std::runtime_error("Unexpected tokenizer input: " + std::string(text));
        return it->second;
    };
}
Sources sources_for(const Json& data) {
    Sources sources;
    for (const auto& id : data.at("ids").get<Strings>()) {
        sources.push_back(
            {id, "src/map/__tests__/fixtures/" + id, std::nullopt, std::string(kRoot) + id});
    }
    auto duplicate = sources.at(0);
    duplicate.id = data.at("duplicate").get<std::string>();
    sources.insert(sources.begin(), duplicate);
    return sources;
}
Json hits_json(const Hits& hits) {
    auto rows = Json::array();
    for (const auto& hit : hits) {
        rows.push_back(take(map::encode_hit(hit)));
    }
    return rows;
}
void check_postings(const map::DomainMapIndex& index, const Json& expected) {
    LAPILLI_CHECK_EQ(index.projects, expected.at("projects").get<Strings>());
    auto postings = Json::array();
    for (const auto& [token, entries] : index.postings) {
        auto rows = Json::array();
        for (const auto& posting : entries)
            rows.push_back({{"record", posting.record}, {"weight", posting.weight}});
        postings.push_back(Json::array({token.text, rows}));
    }
    LAPILLI_CHECK_EQ(postings, expected.at("postings"));
    auto aliases = Json::array();
    for (const auto& [alias, records] : index.alias_exact)
        aliases.push_back(Json::array({alias.text, records}));
    LAPILLI_CHECK_EQ(aliases, expected.at("aliases"));
}
void check_queries(const map::DomainMapIndex& index, const Json& expected,
                   const map::Tokenizer& tokenize) {
    check_postings(index, expected);
    for (const auto& test : expected.at("searches")) {
        const auto query = test.at("query").get<std::string>();
        const auto& opts = test.at("options");
        map::SearchDomainMapOptions options;
        if (opts.contains("projects")) options.projects = opts.at("projects").get<Strings>();
        if (opts.contains("limit")) options.limit = opts.at("limit").get<double>();
        const auto pairs = take(map::query_bigram_pairs(query));
        LAPILLI_CHECK_EQ(Json(pairs), test.at("pairs"));
        const auto hits = take(map::search_domain_map(index, query, options, tokenize));
        LAPILLI_CHECK_EQ(hits_json(hits), test.at("hits"));
        LAPILLI_CHECK_EQ(take(map::format_search_hits(query, hits)),
                         test.at("text").get<std::string>());
    }
}
void check_bundle() {
    const auto data = read("oracle.json");
    const auto tokenize = node_tokens(data);
    const auto sources = sources_for(data);
    map::LoadBundleOptions options;
    options.roster = map::ProjectRoster{};
    const auto bundle = take(map::load_domain_map_bundle(sources, options, tokenize));
    LAPILLI_CHECK_EQ(bundle.notes, data.at("notes").get<Strings>());
    LAPILLI_CHECK_EQ(bundle.maps.size(), data.at("shows").size());
    for (std::size_t i = 0; i < bundle.maps.size(); ++i) {
        const auto& project = bundle.maps[i];
        const auto env = read(project.project + "/web/domain-map.json");
        const auto& original = env.at("data");
        LAPILLI_CHECK_EQ(project.version, original.at("version").get<std::string>());
        LAPILLI_CHECK_EQ(project.source_key, original.at("sourceKey").get<std::string>());
        LAPILLI_CHECK_EQ(project.roster_key, original.at("rosterKey").get<std::string>());
        LAPILLI_CHECK_EQ(take(map::format_project_map(project)),
                         data.at("shows").at(i).get<std::string>());
        LAPILLI_CHECK_EQ(project.records.size(), original.at("records").size());
        for (std::size_t at = 0; at < project.records.size(); ++at)
            LAPILLI_CHECK_EQ(take(map::encode_record(project.records[at])),
                             original.at("records").at(at));
    }
    check_queries(bundle.index, data.at("bundle"), tokenize);
}
void check_ties() {
    const auto data = read("oracle.json");
    const auto tokenize = node_tokens(data);
    const auto env = read("ordering/web/domain-map.json");
    const auto& original = env.at("data");
    const map::MapProjectSource source{"z", "", std::nullopt, std::string(kRoot) + "ordering"};
    const auto project =
        take(map::read_prepared(source, original.at("sourceKey").get<std::string>(),
                                original.at("rosterKey").get<std::string>()));
    LAPILLI_CHECK(project);
    const auto index = take(map::build_domain_map_index(std::span(&*project, 1), tokenize));
    check_queries(index, data.at("ties"), tokenize);
    for (const double limit :
         {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        LAPILLI_CHECK(
            take(map::search_domain_map(index, "test", {limit, std::nullopt}, tokenize)).empty());
    }
}
void check_cache() {
    const auto data = read("oracle.json");
    const auto sources = sources_for(data);
    const auto env = read(sources.at(1).id + "/web/domain-map.json");
    const auto key = env.at("data").at("sourceKey").get<std::string>();
    const auto roster = env.at("data").at("rosterKey").get<std::string>();
    auto source = sources.at(0);
    const auto renamed = take(map::read_prepared(source, key, roster));
    LAPILLI_CHECK(renamed);
    LAPILLI_CHECK_EQ(renamed->project, source.id);
    LAPILLI_CHECK_EQ(renamed->records.at(0).project, sources.at(1).id);
    LAPILLI_CHECK(!take(map::read_prepared(source, key + "!", roster)));
    LAPILLI_CHECK(!take(map::read_prepared(source, key, roster + "!")));
    source.cache_dir.reset();
    LAPILLI_CHECK(!take(map::read_prepared(source, key, roster)));
    map::LoadBundleOptions options;
    options.roster = map::ProjectRoster{{}, "offline"};
    const auto result = map::load_domain_map_bundle(sources, options, node_tokens(data));
    LAPILLI_CHECK(!result && result.error().code == map::MapErrorCode::CacheMiss);
    const auto empty = take(map::load_domain_map_bundle({}, options, node_tokens(data)));
    LAPILLI_CHECK(empty.index.records.empty() && empty.maps.empty() && empty.notes.empty());
}
void check_inputs() {
    const auto data = read("oracle.json");
    for (const auto& test : data.at("aliases")) {
        const auto input = test.at("input").get<std::string>();
        LAPILLI_CHECK_EQ(take(map::normalize_alias(input)),
                         test.at("normalized").get<std::string>());
        LAPILLI_CHECK_EQ(take(map::alias_keys(std::span(&input, 1))),
                         test.at("keys").get<Strings>());
        LAPILLI_CHECK_EQ(take(map::path_tokens(input)), test.at("path").get<Strings>());
    }
    for (const auto& test : data.at("rosters")) {
        map::ProjectRoster roster;
        if (!test.at("error").is_null()) roster.error = test.at("error").get<std::string>();
        for (const auto& code : test.at("codes"))
            roster.codes.push_back({code.at("id").get<std::string>(),
                                    code.at("name").get<std::string>(),
                                    code.at("code").get<std::string>()});
        LAPILLI_CHECK_EQ(take(map::project_codes_key(roster)), test.at("key").get<std::string>());
    }
}
const lapilli::test::Register bundle_case{"Node prepared maps, ordered postings and searches",
                                          check_bundle};
const lapilli::test::Register ties_case{"Kind, en-US and stable equal-score ordering", check_ties};
const lapilli::test::Register cache_case{"Registry rename and stale source or roster", check_cache};
const lapilli::test::Register inputs_case{"JS aliases, path tokens and roster keys", check_inputs};
} // namespace
} // namespace anatomia::tests::map_search
