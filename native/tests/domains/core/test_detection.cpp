#include "dag/extract.hpp"
#include "domains/core/assignment.hpp"
#include "domains/core/cache.hpp"
#include "domains/core/card.hpp"
#include "domains/core/compile.hpp"
#include "domains/core/regex_source.hpp"
#include "domains/core/warnings.hpp"
#include "graph/in_memory.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>
#include <lapilli/text.hpp>

#include <filesystem>
#include <fstream>
namespace {
namespace dom = anatomia::domains;
using lapilli::Json;
Json oracle(const std::string& name) {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw(name, 200000));
}
constexpr auto kRegex = "V8 syntax messages and inline flag guidance match Node byte for byte";
LAPILLI_TEST(kRegex) {
    const auto data = oracle("regex.json");
    LAPILLI_CHECK(data.size() >= 15);
    for (const auto& entry : data) {
        const auto source = entry.at("source").get<std::string>();
        const auto problem = dom::regex_source_problem(source);
        if (entry.at("problem").is_null())
            LAPILLI_CHECK(!problem);
        else
            LAPILLI_CHECK_EQ(problem.value(), entry.at("problem").get<std::string>());
    }
    const Json params = {{"callerPattern", "["}, {"calleePattern", "."}, {"other", "["}};
    LAPILLI_CHECK_EQ(dom::invalid_regex_params(&params).size(), 1U);
}
void read_rules(const std::string& line, std::vector<anatomia::NodeFilter>& filters) {
    const auto data = lapilli::json::parse(line);
    for (const auto& item : data.at("membership")) {
        anatomia::NodeFilter filter;
        filter.path_pattern = item.at("pathPattern").get<std::string>();
        filters.push_back(std::move(filter));
    }
}
constexpr auto kMembership = "compare the entire registered path and filter matrix with Node";
// Read definitions before the matrix and compare one bit per rule.
LAPILLI_TEST(kMembership) {
    std::ifstream stream("domains.golden");
    LAPILLI_CHECK(stream);
    std::string line;
    std::vector<anatomia::NodeFilter> filters;
    std::size_t checks = 0;
    while (std::getline(stream, line)) {
        if (line.starts_with('{')) {
            read_rules(line, filters);
            continue;
        }
        const auto sep = line.rfind(' ');
        LAPILLI_CHECK(sep != std::string::npos);
        anatomia::CodeNode node;
        node.source_range.file_path = line.substr(0, sep);
        const auto bits = line.substr(sep + 1);
        LAPILLI_CHECK_EQ(bits.size(), filters.size());
        for (std::size_t i = 0; i < bits.size(); ++i) {
            const auto match = dom::matches_filter(node, filters[i]);
            LAPILLI_CHECK(match && (*match ? '1' : '0') == bits[i]);
            ++checks;
        }
    }
    LAPILLI_CHECK(stream.eof() && filters.size() >= 142 && checks >= 186304);
}
constexpr auto kOntology =
    "skip JS without executing it, discard an entire bad file, hash the defaults and reject "
    "reserved names";
LAPILLI_TEST(kOntology) {
    std::vector<dom::OntologySkip> skips;
    dom::LoadOntologyOptions options;
    options.on_skip = [&](const auto& skip) {
        // Retain the reason as well as the path.
        skips.push_back(skip);
    };
    options.builtins = dom::BuiltinMode::All;
    lapilli::fs::write_file("repo/spec/domains/plugin.mjs", "throw new Error('not executable');");
    lapilli::fs::write_file("repo/spec/domains/plugin.js", "throw new Error('not executable');");
    const auto path = dom::resolve_committed_ontology_dir("repo");
    LAPILLI_CHECK(path && *path);
    auto ontology = dom::load_ontology(**path, options);
    LAPILLI_CHECK(ontology && ontology->domains.size() == 2 && skips.size() == 2);
    const auto expected = oracle("core.json");
    LAPILLI_CHECK_EQ(dom::hash_ontology(*ontology).value(),
                     expected.at("ontology").get<std::string>());
    std::vector<anatomia::FileNode> files(1);
    files[0].path = "Z:/root/a.cpp";
    files[0].content_hash = "source";
    files[0].hash = "ast";
    LAPILLI_CHECK_EQ(dom::detection_cache_key(files, *ontology, "z:\\root").value(),
                     expected.at("detection").get<std::string>());
    LAPILLI_CHECK_EQ(dom::compile_domain_rules(*ontology).value().size(), 2U);
    lapilli::fs::write_file(
        "bad/defs.json",
        R"([{"name":"first","description":"","presetRules":[],"templateRules":[]},{}])");
    LAPILLI_CHECK(!dom::load_ontology("bad", options));
    options.skip_invalid = true;
    options.builtins = dom::BuiltinMode::None;
    ontology = dom::load_ontology("bad", options);
    LAPILLI_CHECK(ontology && ontology->domains.size() == 0);
    LAPILLI_CHECK(!dom::assert_domain_definition_name("  UNASSIGNED "));
}
constexpr auto kGraph = "Tarjan component order, fan-in, tags, boolean composition and self loops";
LAPILLI_TEST(kGraph) {
    anatomia::graph::CodeGraph raw;
    for (const auto* name : {"a", "b", "c"}) {
        anatomia::CodeNode node;
        node.id = {name};
        node.name = name;
        raw.nodes.set(node.id, node);
    }
    for (const auto& edge :
         std::vector<anatomia::Edge>{{{"a"}, {"b"}}, {{"b"}, {"a"}}, {{"c"}, {"c"}}}) {
        raw.edges.push_back(edge);
        raw.adjacency.set(edge.from, {edge});
        raw.reverse_adjacency.set(edge.to, {edge});
    }
    const anatomia::graph::InMemoryCodeGraph graph(std::move(raw));
    const auto cycle = dom::no_cycle();
    const auto violations = dom::evaluate_predicate(cycle, graph);
    LAPILLI_CHECK(violations && violations->size() == 2);
    LAPILLI_CHECK_EQ(violations->front().evidence, "cycle among: b -> a");
    LAPILLI_CHECK_EQ(violations->back().evidence, "cycle among: c");
    const auto cap = dom::coupling_cap({"a", 0, 0, {}});
    LAPILLI_CHECK(cap && dom::evaluate_predicate(*cap, graph).value().size() == 2);
    const auto combined = dom::evaluate_predicate({anatomia::Predicate::Or{{cycle, *cap}}}, graph);
    LAPILLI_CHECK(combined && combined->size() == 1 && combined->front().anchors.size() == 3);
    LAPILLI_CHECK(
        dom::evaluate_predicate({anatomia::Predicate::Not(cycle)}, graph).value().empty());
}
constexpr auto kTemplate = "real parser, detached body lifetime and recorded binding reuse";
LAPILLI_TEST(kTemplate) {
    const auto tree = anatomia::dag::parse(u"void submit(){fee(price);}", anatomia::Lang::Cpp);
    LAPILLI_CHECK(tree);
    auto functions = anatomia::dag::extract_functions(*tree);
    LAPILLI_CHECK_EQ(functions.size(), 1U);
    auto& fn = functions.front();
    fn.id = anatomia::AnchorId{"a"};
    const dom::TemplateRule rule{"fee", "fee($PRICE)", {"PRICE"}, anatomia::Lang::Cpp, false, {}};
    const auto prepared = dom::prepare_template_matchers(std::span(&rule, 1));
    LAPILLI_CHECK(prepared);
    dom::record_template_matches(*prepared, functions);
    fn.body_ast.reset();
    const auto match = dom::match_template(rule, fn);
    LAPILLI_CHECK(match && *match && (**match).bindings.has("$PRICE"));
    LAPILLI_CHECK_EQ(*(**match).bindings.get("$PRICE"), "price");
    const auto result = dom::evaluate_template(rule, functions);
    LAPILLI_CHECK(result && result->size() == 1 &&
                  result->front().evidence.ends_with("($PRICE=price)"));
}
constexpr auto kCard = "deterministic in-memory card hit, policy refusal and semantic health";
LAPILLI_TEST(kCard) {
    anatomia::graph::InMemoryCodeGraph graph;
    dom::DetectionResult domain;
    domain.domain = "demo";
    domain.implementors = {anatomia::AnchorId{"x"}};
    domain.conforms = true;
    const auto cache = dom::create_card_cache();
    std::size_t calls = 0;
    auto client =
        [&](std::string_view prompt) -> anatomia::Expected<std::string, dom::DomainDiagnostic> {
        ++calls;
        LAPILLI_CHECK(prompt.contains("<unknown> [anchor=x]"));
        return std::string(R"({"summary":"done","complexity":"high","rules":[1,"two"]})");
    };
    for (int i = 0; i < 2; ++i) {
        auto card = dom::generate_card("demo", domain, graph, client, cache.get());
        LAPILLI_CHECK(card && card->summary == "done" && card->rules.front() == "1" &&
                      card->complexity == dom::DomainCard::Complexity::High);
    }
    domain.role = dom::DomainRole::Policy;
    LAPILLI_CHECK(!dom::generate_card("demo", domain, graph, client, cache.get()));
    LAPILLI_CHECK_EQ(calls, 1U);
    const std::vector<anatomia::FunctionNode> functions(20);
    const auto summary = dom::assess_domain_health({"without-taxonomy", functions, {}});
    LAPILLI_CHECK_EQ(summary.warnings.size(), 1U);
    lapilli::fs::write_file("taxonomy/spec/data/sample.taxonomy.json", R"({"domains":[1,2,3]})");
    const auto taxonomy = dom::assess_domain_health({"taxonomy", {}, {}});
    LAPILLI_CHECK(taxonomy.warnings.size() == 1 &&
                  taxonomy.warnings.front().details.threshold == 2);
}
} // namespace
