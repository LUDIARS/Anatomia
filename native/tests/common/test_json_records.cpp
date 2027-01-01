// The JSON of the shared records, compared with what the Node MCP server sent.
#include "common/json_records.hpp"
#include "common/records/fields.hpp"

#include <lapilli/json.hpp>

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
using namespace anatomia;

int failures = 0;

void same(std::string_view what, const Json& actual, std::string_view expected) {
    const auto text = lapilli::json::stringify(actual);
    if (text == expected) return;
    std::cerr << what << "\n  actual   " << text << "\n  expected " << expected << '\n';
    ++failures;
}

void test_rules() {
    NodeFilter checkout;
    checkout.name_pattern = "^checkout$";
    NodeFilter tagged;
    tagged.kind = NodeKind::Method;
    tagged.path_pattern = "src/";
    tagged.tags = {{"hotPath"}};
    const Rule rule{.id = "market/preset#0",
                    .scope = RuleScope::Domain,
                    .description = "商品の代金を計算する",
                    .predicate = {Predicate::EdgeForbidden{checkout, tagged, EdgeKind::Calls}},
                    .severity = RuleSeverity::Warn};
    same("rule", records::encode(rule),
         R"({"id":"market/preset#0","scope":"domain","description":"商品の代金を計算する",)"
         R"("predicate":{"type":"EdgeForbidden","from":{"namePattern":"^checkout$"},)"
         R"("to":{"kind":"method","pathPattern":"src/","tags":["hotPath"]},"kind":"calls"},)"
         R"("severity":"warn"})");
    const Predicate nested{
        Predicate::And{{{Predicate::FanInCap{checkout, 2.5, std::nullopt}},
                        {Predicate::Or{{{Predicate::FanOutCap{checkout, 3, EdgeKind::Reads}},
                                        {Predicate::Not{{Predicate::TemplatePredicate{"t"}}}}}}},
                        {Predicate::NoCycle{{}, EdgeKind::Includes}}}}};
    same("predicate", records::encode(nested),
         R"({"type":"And","children":[{"type":"FanInCap","target":{"namePattern":"^checkout$"},)"
         R"("max":2.5},{"type":"Or","children":[{"type":"FanOutCap","target":)"
         R"({"namePattern":"^checkout$"},"max":3,"kind":"reads"},{"type":"Not","child":)"
         R"({"type":"TemplatePredicate","templateId":"t"}}]},)"
         R"({"type":"NoCycle","scope":{},"kind":"includes"}]})");
    for (const auto& predicate : {rule.predicate, nested}) {
        const auto written = records::encode(predicate);
        const auto read = records::detail::decode<Predicate>(written);
        same("read predicate", read ? records::encode(*read) : Json(nullptr),
             lapilli::json::stringify(written));
    }
    if (records::detail::decode<Predicate>({{"type", "Xor"}, {"children", Json::array()}}) ||
        records::detail::decode<Predicate>({{"type", "Not"}, {"child", nullptr}}))
        same("unknown predicate", "accepted", "null");
}

void test_graph() {
    CodeNode node{.id = {"f700"},
                  .name = "checkout",
                  .signature_shape = std::nullopt,
                  .kind = NodeKind::Function,
                  .source_range = {{2, 7}, {5, 1}, "a.ts"},
                  .tags = std::nullopt};
    same("node", records::encode(node),
         R"({"id":"f700","name":"checkout","kind":"function","sourceRange":)"
         R"({"start":{"line":2,"column":7},"end":{"line":5,"column":1},"filePath":"a.ts"}})");
    same("edges", records::encode(std::vector{Edge{{"a"}, {"b"}, EdgeKind::Overrides}}),
         R"([{"from":"a","to":"b","kind":"overrides"}])");
    same("link", records::encode(Link{{"a"}, "s", 0.5, LinkEvidence::Semantic, true}),
         R"({"from":"a","to":"s","confidence":0.5,"evidence":"semantic","ratified":true})");
}

void test_supply() {
    const GateResult gate{GateResult::Gate::CouplingDelta, false, {{"a"}}, "split"};
    same("verdict", records::encode(Verdict{false, {gate}, {{"a"}}, std::nullopt}),
         R"({"pass":false,"gates":[{"gate":"coupling_delta","pass":false,"anchors":["a"],)"
         R"("suggestion":"split"}],"anchors":["a"],"suggestion":null})");
    ContextBundle bundle;
    bundle.impact_radius = {{"b"}};
    bundle.existing_domains = {"market"};
    bundle.nearest_entries = {{"e", {"process"}, "main", "src/main.ts", 2}};
    same("bundle", records::encode(bundle),
         R"({"landingAnchor":null,"applicableRules":[],"specClauses":[],"exemplars":[],)"
         R"("impactRadius":["b"],"existingDomains":["market"],"nearestEntries":)"
         R"([{"entryId":"e","classes":["process"],"name":"main","path":"src/main.ts",)"
         R"("distance":2}]})");
}
} // namespace

int main() {
    test_rules();
    test_graph();
    test_supply();
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
