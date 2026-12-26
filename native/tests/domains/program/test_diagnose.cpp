#include "../../knowledge/derive_cases.hpp"
#include "domains/program/diagnose.hpp"
#include "modules/types.hpp"

namespace anatomia::domains {
namespace {
constexpr auto kDiagnosis =
    "classify analysis functions using the module inventory and retain unmatched files";
LAPILLI_TEST(kDiagnosis) {
    const auto row = knowledge::cases::derive_fixture().at("program").at("diagnosis");
    std::vector<FunctionNode> functions;
    for (const std::string path : {"src/a", "src/b", "misc", "lib"}) {
        FunctionNode fn;
        fn.id = AnchorId{"s" + std::to_string(functions.size())};
        fn.name = "f";
        fn.signature = "f()";
        fn.signature_shape = fn.signature;
        fn.source_range = {{1, 0}, {3, 0}, "/repo/sample/" + path + "/f.ts"};
        functions.push_back(std::move(fn));
    }
    ProgramDomainConfig config;
    config.layers = {{"data/*", "infrastructure"}, {"src/**", "domain"}};
    config.merge_coupling_threshold = 0.5;
    config.order = std::vector<std::string>{"infrastructure", "domain"};
    config.allow.emplace().set("domain", {"infrastructure"});
    config.allow->set("infrastructure", {});
    const auto inputs = build_program_domain_inputs("/repo/sample", functions);
    LAPILLI_CHECK_EQ(inputs.modules.size(), 4U);
    const auto report = diagnose_program_domains({"/repo/sample", functions, {}, &config}).value();
    LAPILLI_CHECK_EQ(report.graph.definition_fingerprint,
                     knowledge::cases::field(row.at("graph"), "definitionFingerprint"));
    LAPILLI_CHECK_EQ(report.totals.domains, 3U);
    LAPILLI_CHECK_EQ(report.totals.unclassified_symbols, 1U);
    LAPILLI_CHECK_EQ(report.unclassified.at(0).sample_symbol_ids.at(0), "s2");
}
} // namespace
} // namespace anatomia::domains
