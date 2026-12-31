// @spec feature: context 供給（ContextBundle / landing / impact）
#include "cache/store.hpp"
#include "context/load_context.hpp"
#include "supply/cache.hpp"
#include "supply/detectors.hpp"
#include "supply/hotspots.hpp"
#include "supply/katakana_latin.hpp"
#include "supply/relevance.hpp"
#include "supply/thresholds.hpp"
#include "supply/verify_inputs.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::supply {
namespace {
constexpr std::array<std::string_view, 7> kMetricNames{
    "domainOverlap", "sharedStateFanIn", "crossDomainDepth", "cyclomatic",
    "fanIn",         "fanOut",           "coupling"};

const Json& oracle() {
    static const auto data = lapilli::json::parse_strict(
        lapilli::fs::read_file_or_throw("golden/09/supply.json", lapilli::unlimited));
    return data;
}

core::AnalysisContext context_of(const Json& sample) {
    auto context =
        sample.contains("context")
            ? tests::context::parse_context(lapilli::json::stringify(sample.at("context")))
            : tests::context::load_context(lapilli::fs::from_utf8(
                  "golden/context/" + sample.at("name").get<std::string>() + ".json"));
    LAPILLI_CHECK(context.has_value());
    return std::move(*context);
}

template <class T>
Json nullable(const std::optional<T>& value) {
    return value ? Json(*value) : Json(nullptr);
}

Json row(const Sibling& sibling) {
    Json value = {{"anchor", sibling.anchor.value},
                  {"name", sibling.name},
                  {"layer", nullable(sibling.layer)}};
    if (sibling.references) value["references"] = *sibling.references;
    return value;
}

Json rows(const SupplyResult<std::vector<Sibling>>& siblings) {
    LAPILLI_CHECK(siblings.has_value());
    Json values = Json::array();
    for (const auto& sibling : *siblings) values.push_back(row(sibling));
    return values;
}

Json rows(const SupplyResult<std::vector<Landing>>& landings) {
    LAPILLI_CHECK(landings.has_value());
    Json values = Json::array();
    for (const auto& landing : *landings) {
        Json value = {{"domain", landing.domain},
                      {"anchor", landing.anchor ? Json(landing.anchor->value) : Json(nullptr)},
                      {"layer", nullable(landing.layer)},
                      {"confidence", landing.confidence}};
        if (landing.proposal) value["proposal"] = *landing.proposal;
        values.push_back(std::move(value));
    }
    return values;
}

Json rows(const std::vector<DomainScore>& scores) {
    Json values = Json::array();
    for (const auto& item : scores) values.push_back({{"name", item.name}, {"score", item.score}});
    return values;
}

Json rows(const SupplyResult<std::vector<HotspotRow>>& hotspots) {
    LAPILLI_CHECK(hotspots.has_value());
    Json values = Json::array();
    for (const auto& item : *hotspots)
        values.push_back({{"anchor", item.anchor.value},
                          {"name", item.name},
                          {"file", item.file},
                          {"line", item.line},
                          {"coupling", item.coupling},
                          {"cyclomatic", item.cyclomatic},
                          {"fanIn", item.fan_in},
                          {"fanOut", item.fan_out},
                          {"domainOverlap", item.domain_overlap},
                          {"crossDomainDepth", item.cross_domain_depth}});
    return values;
}

Json ids(const std::vector<SpecClause>& clauses) {
    Json values = Json::array();
    for (const auto& clause : clauses) values.push_back(clause.id);
    return values;
}

// Name a copied function by its position in the analysis, which the reference stores.
Json positions(const core::AnalysisContext& ctx, const std::vector<FunctionNode>& functions) {
    Json values = Json::array();
    for (const auto& function : functions) {
        const auto same = [&](const FunctionNode& other) {
            return other.id == function.id && other.name == function.name &&
                   other.source_range.file_path == function.source_range.file_path &&
                   other.source_range.start.line == function.source_range.start.line;
        };
        values.push_back(
            std::distance(ctx.functions.begin(), std::ranges::find_if(ctx.functions, same)));
    }
    return values;
}

// Compare numbers as JSON.stringify prints them, regardless of the parsed representation.
void check_same(const Json& actual, const Json& expected) {
    LAPILLI_CHECK_EQ(lapilli::json::stringify(actual), lapilli::json::stringify(expected));
}

Json table(const Thresholds& thresholds) {
    Json values = Json::object();
    for (std::size_t i = 0; i < thresholds.size(); ++i) {
        const auto& item = thresholds.at(i);
        values[kMetricNames.at(i)] = {
            {"median", item.median}, {"upper", item.upper}, {"n", item.n}};
    }
    return values;
}

constexpr auto kTokens = "Tokens split camelCase, emit bigrams and translate katakana words";
LAPILLI_TEST(kTokens) {
    LAPILLI_CHECK(oracle().at("tokens").size() > 15);
    for (const auto& sample : oracle().at("tokens"))
        LAPILLI_CHECK_EQ(Json(tokenize_relevance_text(sample.at("text").get<std::string>())),
                         sample.at("expected"));
    for (const auto& sample : oracle().at("latin"))
        LAPILLI_CHECK_EQ(Json(latin_tokens_for_katakana(sample.at("text").get<std::string>())),
                         sample.at("expected"));
}

constexpr auto kTasks = "Every task finds the domains, landings and references Node finds";
LAPILLI_TEST(kTasks) {
    for (const auto& sample : oracle().at("contexts")) {
        const auto ctx = context_of(sample);
        const auto clauses = ctx.spec_clauses.value_or(std::vector<SpecClause>{});
        const auto lookups = landing_injections(ctx);
        LAPILLI_CHECK_EQ(sample.at("byTask").size(), 13U);
        for (const auto& item : sample.at("byTask")) {
            const auto task = item.at("task").get<std::string>();
            check_same(rows(score_domains(ctx, task)), item.at("scores"));
            check_same(
                rows(resolve_landing({.description = task, .domain_hints = std::nullopt},
                                     lookups.detector, lookups.layer_rules, lookups.siblings)),
                item.at("landings"));
            LAPILLI_CHECK_EQ(ids(rank_spec_clauses(task, clauses)), item.at("clauses"));
            LAPILLI_CHECK_EQ(positions(ctx, rank_exemplars(task, ctx.functions)),
                             item.at("exemplars"));
        }
        for (const auto& item : sample.at("domains")) {
            const auto domain = item.at("domain").get<std::string>();
            LAPILLI_CHECK_EQ(nullable(lookups.layer_rules.layer_for(domain)), item.at("layer"));
            check_same(rows(lookups.siblings(domain, std::nullopt)), item.at("siblings"));
            check_same(rows(lookups.siblings(domain, "given")), item.at("given"));
        }
    }
}

constexpr auto kLimits = "Result limits follow Array#slice, including fractions and NaN";
LAPILLI_TEST(kLimits) {
    for (const auto& sample : oracle().at("contexts")) {
        const auto ctx = context_of(sample);
        const auto clauses = ctx.spec_clauses.value_or(std::vector<SpecClause>{});
        for (const auto& item : sample.at("byLimit")) {
            std::optional<double> limit;
            if (item.contains("limit"))
                limit = item.at("limit").is_null() ? std::numeric_limits<double>::quiet_NaN()
                                                   : item.at("limit").get<double>();
            const RelevanceOptions options{
                .top_clauses = limit, .top_exemplars = limit, .embedder = {}};
            LAPILLI_CHECK_EQ(ids(rank_spec_clauses("会計 total", clauses, options)),
                             item.at("clauses"));
            LAPILLI_CHECK_EQ(positions(ctx, rank_exemplars("load total", ctx.functions, options)),
                             item.at("exemplars"));
            LAPILLI_CHECK_EQ(positions(ctx, rank_exemplars("xyzzy", ctx.functions, options)),
                             item.at("none"));
        }
    }
}

constexpr auto kPrecedent = "Own layers beat vendored code, then references, then the anchor";
LAPILLI_TEST(kPrecedent) {
    const auto decode = [](const Json& values) {
        std::vector<Sibling> siblings;
        for (const auto& value : values) {
            Sibling item{.anchor = {value.at("anchor").get<std::string>()},
                         .name = value.at("name").get<std::string>(),
                         .layer = std::nullopt,
                         .references = std::nullopt};
            if (!value.at("layer").is_null()) item.layer = value.at("layer").get<std::string>();
            if (value.contains("references"))
                item.references = value.at("references").get<std::size_t>();
            siblings.push_back(std::move(item));
        }
        return siblings;
    };
    for (const auto& sample : oracle().at("precedents")) {
        const auto pick = pick_precedent(decode(sample.at("siblings")));
        LAPILLI_CHECK_EQ(pick ? row(*pick) : Json(nullptr), sample.at("pick"));
    }
    for (const auto& sample : oracle().at("landings")) {
        LandingTask task;
        if (sample.contains("hints"))
            task.domain_hints = sample.at("hints").get<std::vector<std::string>>();
        const LayerRules rules{[&](std::string_view domain) -> std::optional<std::string> {
            const auto& layers = sample.at("layers");
            const auto found = layers.find(domain);
            if (found == layers.end()) return std::nullopt;
            return found->get<std::string>();
        }};
        const auto landings = resolve_landing(
            task,
            [&](const LandingTask&) -> SupplyResult<std::vector<std::string>> {
                return sample.at("detected").get<std::vector<std::string>>();
            },
            rules,
            [&](std::string_view domain, auto) -> SupplyResult<std::vector<Sibling>> {
                return decode(sample.at("known").value(std::string{domain}, Json::array()));
            });
        check_same(rows(landings), sample.at("expected"));
    }
}

constexpr auto kLookupFailure = "A failed detector or lookup stops the landing with its diagnostic";
LAPILLI_TEST(kLookupFailure) {
    const SupplyFailure failure{SupplyError::Graph, "graph is gone"};
    const LayerRules rules{[](std::string_view) { return std::nullopt; }};
    const auto undetected =
        resolve_landing({.description = "x", .domain_hints = std::nullopt},
                        [&](const LandingTask&) -> SupplyResult<std::vector<std::string>> {
                            return Unexpected{failure};
                        },
                        rules, {});
    LAPILLI_CHECK(!undetected);
    LAPILLI_CHECK_EQ(undetected.error().message, failure.message);
    const auto unknown =
        resolve_landing({.description = "x", .domain_hints = std::vector<std::string>{"a"}}, {},
                        rules, [&](std::string_view, auto) -> SupplyResult<std::vector<Sibling>> {
                            return Unexpected{failure};
                        });
    LAPILLI_CHECK(!unknown);
    LAPILLI_CHECK(unknown.error().code == SupplyError::Graph);
    LAPILLI_CHECK_EQ(to_string(SupplyError::Graph), "graph query failed");
}

constexpr auto kSiblings = "The convention sample comes from the file, then from its directory";
LAPILLI_TEST(kSiblings) {
    for (const auto& sample : oracle().at("contexts")) {
        const auto ctx = context_of(sample);
        const auto changed =
            std::span{ctx.functions}.first(std::min<std::size_t>(2, ctx.functions.size()));
        for (const auto& item : sample.at("siblings")) {
            std::optional<std::string> target;
            if (item.contains("target")) target = item.at("target").get<std::string>();
            LAPILLI_CHECK_EQ(positions(ctx, select_siblings(ctx, target, {})), item.at("all"));
            LAPILLI_CHECK_EQ(positions(ctx, select_siblings(ctx, target, changed)),
                             item.at("others"));
        }
    }
}

constexpr auto kThresholds = "Cutoffs and hotspots follow the repository's own distribution";
LAPILLI_TEST(kThresholds) {
    for (const auto& sample : oracle().at("contexts")) {
        const auto ctx = context_of(sample);
        const auto thresholds = verify_thresholds(ctx);
        LAPILLI_CHECK(thresholds.has_value());
        check_same(table(*thresholds), sample.at("thresholds"));
        const auto metrics = compute_metrics(ctx.graph, membership_of(ctx));
        LAPILLI_CHECK(metrics.has_value());
        check_same(table(derive_thresholds(*metrics, {.upper_percentile = 0.5})),
                   sample.at("wide"));
        check_same(rows(build_hotspots(ctx)), sample.at("hotspots"));
        check_same(rows(build_hotspots(ctx, 3)), sample.at("top"));
    }
    for (const auto& sample : oracle().at("percentiles"))
        check_same(percentile(sample.at("values").get<std::vector<double>>(),
                              sample.at("p").get<double>()),
                   sample.at("expected"));
    LAPILLI_CHECK(std::isnan(percentile(std::vector{1.0, 2.0}, std::nan(""))));
    check_same(table(derive_thresholds({})), oracle().at("empty"));

    std::vector<NodeMetrics> flat(3);
    for (std::size_t i = 0; i < flat.size(); ++i) flat.at(i).coupling = i + 1;
    const auto cutoffs = derive_thresholds(flat);
    check_same(table(cutoffs), oracle().at("flat"));
    for (const auto& sample : oracle().at("flags")) {
        const auto name = sample.at("key").get<std::string>();
        const auto* const key = std::ranges::find(kMetricNames, name);
        LAPILLI_CHECK(key != kMetricNames.end());
        LAPILLI_CHECK_EQ(
            is_flagged(cutoffs,
                       kMetricKeys.at(static_cast<std::size_t>(key - kMetricNames.begin())),
                       sample.at("value").get<double>()),
            sample.at("expected").get<bool>());
    }
}

constexpr auto kBundleCache = "Every request of a process shares one bundle cache";
LAPILLI_TEST(kBundleCache) {
    const auto first = shared_bundle_cache();
    const auto second = shared_bundle_cache();
    LAPILLI_CHECK(first && second);
    LAPILLI_CHECK(*first == *second);
    LAPILLI_CHECK((*first)->set("bundle-key", Json{{"landingAnchor", nullptr}}).has_value());
    LAPILLI_CHECK((*second)->get("bundle-key").value().at("landingAnchor").is_null());
}
} // namespace
} // namespace anatomia::supply
