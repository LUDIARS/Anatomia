#include "dag/measure.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <array>
#include <string>
#include <vector>

namespace anatomia::dag {
namespace {
using lapilli::Json;

Json reference() {
    return lapilli::json::parse(
        lapilli::fs::read_file_or_throw("golden/04/measure.json", 1U << 20));
}
std::string field(const Json& row, std::string_view key) { return row.at(key).get<std::string>(); }
Lang language(const Json& row) {
    constexpr std::array<std::string_view, 4> kNames{"cpp", "c_sharp", "typescript", "tsx"};
    const auto found = std::ranges::find(kNames, field(row, "lang"));
    return static_cast<Lang>(found - kNames.begin());
}
Json nullable(const Expected<std::optional<std::string>, DagDiagnostic>& value) {
    LAPILLI_CHECK(value.has_value());
    return *value ? Json(**value) : Json();
}
Json encode(const MeasureReport& report) {
    auto categories = Json::array();
    for (const auto& row : report.per_category)
        categories.push_back({{"category", row.category},
                              {"total", row.total},
                              {"ok", row.ok},
                              {"wrong", row.wrong}});
    auto collisions = Json::array();
    for (const auto& [owner, name] : report.collisions)
        collisions.push_back(Json::array({owner, name}));
    return {{"falseInvalidationRate", report.false_invalidation_rate},
            {"falseCollisionRate", report.false_collision_rate},
            {"missedStructureChanges", report.missed_structure_changes},
            {"perCategory", categories},
            {"totalSameMeaning", report.total_same_meaning},
            {"totalDistinct", report.total_distinct},
            {"collisions", collisions}};
}

constexpr auto kHelpers =
    "probes land in the selected body and named hashes match Node in all four grammars";
LAPILLI_TEST(kHelpers) {
    const auto data = reference();
    LAPILLI_CHECK_EQ(data.at("rows").size(), 50U);
    for (const auto& row : data.at("rows")) {
        const auto lang = language(row);
        const auto source = field(row, "source");
        std::optional<std::string> name;
        if (!row.at("name").is_null()) name = field(row, "name");
        const auto at = row.at("occurrence").is_null() ? 0U : row.at("occurrence").get<unsigned>();
        LAPILLI_CHECK_EQ(nullable(insert_body_comment(source, lang, name, at)), row.at("probed"));
        LAPILLI_CHECK_EQ(nullable(hash_named_snippet(source, lang, name, "src/a.x", at)),
                         row.at("hash"));
        LAPILLI_CHECK_EQ(nullable(hash_named_snippet(source, lang, name, "<memory>", at)),
                         row.at("memory"));
        if (row.at("probed").is_null()) continue;
        LAPILLI_CHECK_EQ(
            nullable(hash_named_snippet(field(row, "probed"), lang, name, "src/a.x", at)),
            row.at("probedHash"));
    }
    LAPILLI_CHECK_EQ(nullable(insert_body_comment("int f(){}", Lang::Cpp, "f", 0, "// 語")),
                     data.at("custom"));
    const auto missing = hash_snippet("int x;");
    LAPILLI_CHECK(!missing && missing.error().code == DagError::NoFunction);
    LAPILLI_CHECK_EQ(missing.error().message, field(data, "missing"));
}

constexpr auto kCorpus = "corpus rates, categories and collision owners match Node";
LAPILLI_TEST(kCorpus) {
    const auto data = reference();
    const auto& corpus = data.at("corpus");
    std::vector<SameMeaningCase> same;
    for (const auto& row : corpus.at("sameMeaning")) {
        constexpr std::array<std::string_view, 3> kNames{"formatting", "comment", "local_rename"};
        const auto category = std::ranges::find(kNames, field(row, "category")) - kNames.begin();
        same.push_back({static_cast<SameMeaningCase::Category>(category), field(row, "name"),
                        field(row, "base"), field(row, "variant")});
    }
    std::vector<StructureCase> structure;
    for (const auto& row : corpus.at("structure"))
        structure.push_back({field(row, "name"), field(row, "base"), field(row, "variant")});
    std::vector<DistinctCase> distinct;
    for (const auto& row : corpus.at("distinct"))
        distinct.push_back({field(row, "name"), field(row, "source")});
    const auto report = measure_corpus(same, structure, distinct);
    LAPILLI_CHECK(report.has_value());
    LAPILLI_CHECK_EQ(encode(*report), data.at("report"));
    const auto empty = measure_corpus({}, {}, {});
    LAPILLI_CHECK(empty.has_value());
    LAPILLI_CHECK_EQ(encode(*empty), data.at("empty"));
}
} // namespace
} // namespace anatomia::dag
