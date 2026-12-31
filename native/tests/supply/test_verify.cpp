// @spec verify — 5 ゲート検証パイプライン
// @spec feature: context 供給（ContextBundle / landing / impact）
#include "cache/store.hpp"
#include "common/json_records.hpp"
#include "common/records/fields.hpp"
#include "context/load_context.hpp"
#include "core/bundle.hpp"
#include "core/verdict.hpp"
#include "providers/hash_embedder.hpp"
#include "supply/bundle.hpp"
#include "supply/gates/convention_drift.hpp"
#include "supply/gates/duplication.hpp"
#include "supply/verify.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <array>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::supply {
namespace {
const Json& oracle() {
    static const auto data = lapilli::json::parse_strict(
        lapilli::fs::read_file_or_throw("golden/09/verify.json", lapilli::unlimited));
    return data;
}

std::string text_of(const Json& value) { return lapilli::json::stringify(value); }

void replace_all(std::string& text, std::string_view from, std::string_view to) {
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size()))
        text.replace(at, from.size(), to);
}

core::AnalysisContext parse(const Json& value) {
    auto context = tests::context::parse_context(text_of(value));
    LAPILLI_CHECK(context.has_value());
    return std::move(*context);
}

// The same change as in the generator: the recorded paths move below a directory that is not
// there, and the patch replaces whole fields.
core::AnalysisContext context_of(const std::string& name, const std::string& patch) {
    auto text =
        lapilli::fs::read_file_or_throw("golden/context/" + name + ".json", lapilli::unlimited);
    replace_all(text, "native/tests/fixtures/" + name, "/" + name);
    auto value = lapilli::json::parse_strict(text);
    const auto& fields = oracle().at("patches").at(patch);
    for (const auto& [key, field] : fields.items()) value[key] = field;
    return parse(value);
}

template <class T>
std::vector<T> records_of(const Json& values) {
    std::vector<T> result;
    for (const auto& value : values) {
        auto item = records::detail::decode<T>(value);
        LAPILLI_CHECK(item.has_value());
        result.push_back(std::move(*item));
    }
    return result;
}

template <class T>
std::vector<T> field_of(const Json& value, const char* key) {
    return value.contains(key) ? records_of<T>(value.at(key)) : std::vector<T>{};
}

std::optional<double> number_of(const Json& value, const char* key) {
    return value.contains(key) ? std::optional{value.at(key).get<double>()} : std::nullopt;
}

std::vector<DiffInput::DomainCardText> cards_of(const Json& values) {
    std::vector<DiffInput::DomainCardText> cards;
    for (const auto& value : values)
        cards.push_back(
            {value.at("domain").get<std::string>(), value.at("text").get<std::string>()});
    return cards;
}

Thresholds thresholds_of(const Json& value) {
    constexpr std::array<const char*, 7> kNames{
        "domainOverlap", "sharedStateFanIn", "crossDomainDepth", "cyclomatic",
        "fanIn",         "fanOut",           "coupling"};
    Thresholds result{};
    for (std::size_t i = 0; i < kNames.size(); ++i) {
        const auto& row = value.at(kNames.at(i));
        result.at(i) = {.median = row.at("median").get<double>(),
                        .upper = row.at("upper").get<double>(),
                        .n = row.at("n").get<std::size_t>()};
    }
    return result;
}

core::AnalysisContext graph_context(const Json& graph) {
    return parse({{"repoPath", "/"},
                  {"graph", graph},
                  {"files", Json::array()},
                  {"functions", Json::array()}});
}

Json segments_json(const ContextBundle& bundle) {
    constexpr std::array<std::string_view, 7> kKinds{"domains", "rules",   "spec",   "exemplars",
                                                     "impact",  "entries", "landing"};
    Json values = Json::array();
    for (const auto& segment : order_bundle_segments(bundle))
        values.push_back({{"kind", kKinds.at(static_cast<std::size_t>(segment.kind))},
                          {"immutable", segment.immutable},
                          {"text", segment.text}});
    return values;
}

// Remembers the key, so that both versions can share one persistent store.
class SpyStore final : public cache::ICacheStore {
public:
    [[nodiscard]] std::optional<Json> get(std::string_view key) const override {
        return inner_->get(key);
    }
    [[nodiscard]] Expected<bool, std::string> set(std::string_view key,
                                                  const Json& value) const override {
        ++writes;
        key_written = key;
        return inner_->set(key, value);
    }
    mutable int writes = 0;
    mutable std::string key_written;

private:
    std::shared_ptr<cache::ICacheStore> inner_ = cache::create_memory_store();
};
} // namespace

LAPILLI_TEST("A context bundle matches Node, from the inputs and from the cache") {
    for (const auto& sample : oracle().at("bundles")) {
        const auto ctx =
            context_of(sample.at("name").get<std::string>(), sample.at("patch").get<std::string>());
        const auto& wanted = sample.at("request");
        core::BundleRequest request;
        request.task = wanted.at("task").get<std::string>();
        if (wanted.contains("domainHints"))
            request.domain_hints = wanted.at("domainHints").get<std::vector<std::string>>();
        request.top_clauses = number_of(wanted, "topClauses");
        request.top_exemplars = number_of(wanted, "topExemplars");
        request.max_bundle_bytes = number_of(wanted, "maxBundleBytes");
        SpyStore store;
        for (int round = 0; round < 2; ++round) {
            const auto bundle = core::build_context_bundle(ctx, request, &store);
            LAPILLI_CHECK(bundle.has_value());
            LAPILLI_CHECK_EQ(text_of(records::encode(*bundle)),
                             sample.at("text").get<std::string>());
            LAPILLI_CHECK_EQ(text_of(segments_json(*bundle)), text_of(sample.at("segments")));
        }
        LAPILLI_CHECK_EQ(store.writes, 1);
        LAPILLI_CHECK_EQ(store.key_written, sample.at("key").get<std::string>());
    }
}

LAPILLI_TEST("Bundle assembly sorts and removes repetitions like Node") {
    for (const auto& sample : oracle().at("pieces")) {
        const auto& source = sample.at("inputs");
        BundleInputs inputs;
        for (const auto& id : source.at("landingAnchors"))
            inputs.landing_anchors.push_back({id.get<std::string>()});
        for (const auto& id : source.at("impactRadius"))
            inputs.impact_radius.push_back({id.get<std::string>()});
        inputs.rules = records_of<Rule>(source.at("rules"));
        inputs.spec_clauses = records_of<SpecClause>(source.at("specClauses"));
        inputs.exemplars = records_of<FunctionNode>(source.at("exemplars"));
        inputs.existing_domains = source.at("existingDomains").get<std::vector<std::string>>();
        if (source.contains("nearestEntries"))
            inputs.nearest_entries = records_of<NearestEntry>(source.at("nearestEntries"));
        const auto assembled = assemble_bundle(inputs);
        LAPILLI_CHECK(assembled.has_value());
        LAPILLI_CHECK_EQ(assembled->content_key, sample.at("contentKey").get<std::string>());
        LAPILLI_CHECK_EQ(text_of(records::encode(assembled->bundle)),
                         sample.at("text").get<std::string>());
        LAPILLI_CHECK_EQ(text_of(segments_json(assembled->bundle)), text_of(sample.at("segments")));
    }
}

LAPILLI_TEST("The five gates judge a change like Node") {
    for (const auto& sample : oracle().at("gates")) {
        const auto after = graph_context(sample.at("graph"));
        std::optional<core::AnalysisContext> before;
        if (sample.contains("baseGraph")) before = graph_context(sample.at("baseGraph"));
        DiffInput input{.changed = records_of<FunctionNode>(sample.at("changed")),
                        .graph = after.graph,
                        .base_graph = before ? &before->graph : nullptr,
                        .rules = field_of<Rule>(sample, "rules"),
                        .membership = std::nullopt,
                        .domain_cards = std::nullopt,
                        .spec_clauses = std::nullopt,
                        .links = field_of<Link>(sample, "links"),
                        .thresholds = std::nullopt,
                        .siblings = field_of<FunctionNode>(sample, "siblings")};
        if (sample.contains("domainCards")) input.domain_cards = cards_of(sample.at("domainCards"));
        if (sample.contains("thresholds"))
            input.thresholds = thresholds_of(sample.at("thresholds"));
        VerifyOptions options;
        if (sample.contains("strict")) options.strict_spec_linkage = true;
        options.spec_linkage_min_confidence = number_of(sample, "minConfidence");
        const auto gates =
            build_default_gates({.embed = providers::create_hash_embedder(),
                                 .similarity_threshold = number_of(sample, "similarity")},
                                options);
        const auto verdict = verify(input, gates);
        LAPILLI_CHECK(verdict.has_value());
        LAPILLI_CHECK_EQ(text_of(records::encode(*verdict)), text_of(sample.at("expected")));
    }
}

LAPILLI_TEST("The duplication gate accepts whatever vectors the embedder returns") {
    const auto ctx = graph_context({{"nodes", Json::array()},
                                    {"edges", Json::array()},
                                    {"adjacency", Json::array()},
                                    {"reverseAdjacency", Json::array()}});
    DiffInput input{.changed = records_of<FunctionNode>(oracle().at("changed")),
                    .graph = ctx.graph,
                    .base_graph = nullptr,
                    .rules = std::nullopt,
                    .membership = std::nullopt,
                    .domain_cards = cards_of(oracle().at("cards")),
                    .spec_clauses = std::nullopt,
                    .links = std::nullopt,
                    .thresholds = std::nullopt,
                    .siblings = std::nullopt};
    for (const auto& sample : oracle().at("vectors")) {
        const auto rows = sample.at("rows").get<std::vector<std::vector<double>>>();
        const auto gate = duplication_gate(
            {.embed = [&](std::span<const std::string>)
                 -> providers::ProviderResult<std::vector<std::vector<double>>> { return rows; },
             .similarity_threshold = std::nullopt});
        const auto result = gate.run(input);
        LAPILLI_CHECK(result.has_value());
        LAPILLI_CHECK_EQ(text_of(records::encode(*result)), text_of(sample.at("expected")));
    }
}

LAPILLI_TEST("Names and test paths are classified like Node") {
    constexpr std::array<std::string_view, 5> kStyles{"camel", "pascal", "snake", "word", "other"};
    const auto& texts = oracle().at("texts");
    const auto expected = [](const std::optional<std::string>& value) {
        return value ? Json(*value) : Json(nullptr);
    };
    for (const auto& sample : texts.at("styles")) {
        const auto name = sample.at("name").get<std::string>();
        LAPILLI_CHECK_EQ(
            std::string{kStyles.at(static_cast<std::size_t>(detail::case_style(name)))},
            sample.at("style").get<std::string>());
        LAPILLI_CHECK_EQ(detail::is_jsx_component(name, "a/b.tsx"),
                         sample.at("component").get<bool>());
    }
    for (const auto& sample : texts.at("dominant"))
        LAPILLI_CHECK_EQ(text_of(expected(detail::dominant(
                             sample.at("values").get<std::vector<std::string>>()))),
                         text_of(sample.at("expected")));
    for (const auto& sample : texts.at("suffix"))
        LAPILLI_CHECK_EQ(text_of(expected(detail::common_suffix(
                             sample.at("values").get<std::vector<std::string>>()))),
                         text_of(sample.at("expected")));
    for (const auto& sample : texts.at("components")) {
        std::optional<std::string> path;
        if (sample.contains("path")) path = sample.at("path").get<std::string>();
        LAPILLI_CHECK_EQ(detail::is_jsx_component("Button", path),
                         sample.at("expected").get<bool>());
    }
    for (const auto& sample : texts.at("tests"))
        LAPILLI_CHECK_EQ(is_test_file_path(sample.at("path").get<std::string>()),
                         sample.at("expected").get<bool>());
}

LAPILLI_TEST("A diff gets the verdict that Node gives it, with and without a model") {
    const auto reply = text_of(oracle().at("reply"));
    for (const auto& sample : oracle().at("verdicts")) {
        const auto ctx = context_of("market", sample.at("patch").get<std::string>());
        const auto diff =
            oracle().at("diffs").at(sample.at("diff").get<std::string>()).get<std::string>();
        std::optional<std::string> target;
        if (sample.contains("target")) target = sample.at("target").get<std::string>();
        const auto provided = sample.value("provided", std::string{});
        providers::Providers clients{
            .llm = [&](std::string_view) -> providers::ProviderResult<std::string> {
                if (provided == "llm-error")
                    return Unexpected{providers::ProviderFailure{providers::ProviderError::Response,
                                                                 "model が答えない"}};
                return reply;
            },
            .embed = providers::create_hash_embedder(),
            .llm_model_id = "fixture",
            .embed_model_id = "hash",
            .describe = {}};
        if (provided == "embed-error")
            clients.embed = [](std::span<const std::string>)
                -> providers::ProviderResult<std::vector<std::vector<double>>> {
                return Unexpected{providers::ProviderFailure{providers::ProviderError::Embedding,
                                                             "embed が答えない"}};
            };
        const auto cards = cache::create_memory_store();
        core::VerifyOptions options;
        if (!provided.empty()) {
            options.providers = &clients;
            options.card_cache = cards.get();
            options.embedding_cache = cache::create_memory_store();
        }
        const auto verdict = core::build_verdict(ctx, diff, target, options);
        if (sample.contains("error")) {
            LAPILLI_CHECK(!verdict.has_value());
            LAPILLI_CHECK_EQ(verdict.error().message, sample.at("error").get<std::string>());
            continue;
        }
        LAPILLI_CHECK(verdict.has_value());
        LAPILLI_CHECK_EQ(text_of(records::encode(*verdict)), sample.at("text").get<std::string>());
    }
}
} // namespace anatomia::supply
