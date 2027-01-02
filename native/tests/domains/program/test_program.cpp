#include "../../knowledge/derive_cases.hpp"
#include "domains/program/classify.hpp"
#include "domains/program/config.hpp"
#include "domains/program/deps.hpp"
#include "domains/program/derive.hpp"
#include "domains/program/layer_paths.hpp"
#include "domains/program/layer_policy.hpp"
#include "modules/types.hpp"

namespace anatomia::domains {
namespace {
namespace cases = knowledge::cases;
using Names = std::vector<std::string>;
constexpr auto kModuleGraph =
    "classify dependency paths and merge adjacent modules at the declared threshold";
LAPILLI_TEST(kModuleGraph) {
    cases::Directory dir;
    const auto root = lapilli::fs::to_utf8(dir.scratch_path());
    const auto file = dir.scratch_path() / ".anatomia/layers.json";
    const auto row = cases::derive_fixture().at("program");
    LAPILLI_CHECK(!load_program_domain_config_with_presence(root).value().present);
    lapilli::fs::write_file(file, lapilli::json::stringify(row.at("raw")));
    const auto config = load_program_domain_config(root).value();
    LAPILLI_CHECK_EQ(config.layers.at(0).glob, "src/**");
    LAPILLI_CHECK(is_dependency_artifact_path("./lib/ui.ts"));
    LAPILLI_CHECK(is_dependency_artifact_path("x\\Package.JSON"));
    LAPILLI_CHECK(!is_dependency_artifact_path("src/lib/ui.ts"));
    LAPILLI_CHECK(layer_glob_matches("src/**", "src\\a\\b").value());
    LAPILLI_CHECK(!layer_glob_matches("src/*", "src/a/b").value());
    LAPILLI_CHECK(!layer_glob_matches("?", "x"));
    LAPILLI_CHECK_EQ(layer_of_path(config, "./src/a.ts").value().value(), "domain");
    LAPILLI_CHECK_EQ(layer_of_path(config, "vendor/a.ts").value().value(), "infrastructure");
    std::vector<modules::ModuleUnit> modules;
    std::vector<ProgramSymbol> symbols;
    for (const std::string path : {"src/a", "src/b", "misc", "lib"}) {
        const auto id = "s" + std::to_string(symbols.size());
        const auto name = path.starts_with("src/") ? path.substr(4) : path;
        modules.push_back(
            {path, modules::ModuleGranularity::Dir, name, {AnchorId{id}}, {path + "/f.ts"}});
        symbols.push_back({id, path, path + "/f.ts", {}, {}});
    }
    lapilli::OrderedMap<std::string, double> coupling;
    coupling.set(std::string{"src/a\0src/b", 11}, 1);
    const auto result =
        derive_program_domains({"demo", "rev", modules, symbols, config, &coupling}).value();
    const auto& graph = row.at("graph");
    LAPILLI_CHECK_EQ(result.definition_fingerprint, cases::field(graph, "definitionFingerprint"));
    LAPILLI_CHECK_EQ(result.domains.size(), graph.at("domains").size());
    for (std::size_t i = 0; i < result.domains.size(); ++i) {
        const auto& item = graph.at("domains").at(i);
        LAPILLI_CHECK_EQ(result.domains.at(i).id, cases::field(item, "id"));
        LAPILLI_CHECK(result.domains.at(i).module_ids == item.at("moduleIds").get<Names>());
        LAPILLI_CHECK(result.domains.at(i).code_symbol_ids ==
                      item.at("codeSymbolIds").get<Names>());
    }
    LAPILLI_CHECK_EQ(result.diagnostics.at(0).module_id, "misc");
    symbols.at(2).framework_layer = "service";
    symbols.at(2).dependencies =
        std::vector<ProgramSymbol::Dependency>{ProgramSymbol::Dependency::Ui};
    const auto hints = classify_program_modules(modules, symbols, config).value();
    LAPILLI_CHECK_EQ(hints.at(1).source.value(), ClassifiedModule::Source::Framework);
    symbols.at(2).framework_layer.reset();
    LAPILLI_CHECK_EQ(classify_program_modules(modules, symbols, config).value().at(1).layer.value(),
                     "presentation");
}
constexpr auto kLayerPolicy =
    "validate declaration cycles and distinguish unknown layers from disallowed edges";
LAPILLI_TEST(kLayerPolicy) {
    const auto row = cases::derive_fixture().at("program");
    auto raw = row.at("raw");
    cases::Directory dir;
    const auto root = lapilli::fs::to_utf8(dir.scratch_path());
    const auto file = dir.scratch_path() / ".anatomia/layers.json";
    raw["allow"]["infrastructure"] = Names{"domain"};
    lapilli::fs::write_file(file, lapilli::json::stringify(raw));
    const auto invalid = load_program_domain_config(root);
    LAPILLI_CHECK(!invalid);
    LAPILLI_CHECK_EQ(invalid.error().message, cases::field(row, "cycle"));
    for (const auto& test : row.at("rejected")) {
        lapilli::fs::write_file(file, cases::field(test, "text"));
        const auto rejected = load_program_domain_config(root);
        LAPILLI_CHECK(!rejected);
        LAPILLI_CHECK_EQ(rejected.error().message, cases::field(test, "message"));
    }
    ProgramDomainConfig config;
    LAPILLI_CHECK(!build_layer_policy(config).allows("domain", "presentation").value());
    config.order = Names{"infrastructure", "domain"};
    LAPILLI_CHECK(!build_layer_policy(config).allows("other", "domain").has_value());
    config.allow.emplace().set("domain", {"infrastructure"});
    const auto policy = build_layer_policy(config);
    LAPILLI_CHECK(policy.allows("domain", "infrastructure").value());
    LAPILLI_CHECK(!policy.allows("infrastructure", "domain").has_value());
    LAPILLI_CHECK(!policy.allows("domain", "other").value());
    config.order = Names{"domain", "domain"};
    LAPILLI_CHECK(!validate_layer_declaration(config, {}));
    LAPILLI_CHECK(known_layer_names({}).has("presentation"));
}
} // namespace
} // namespace anatomia::domains
