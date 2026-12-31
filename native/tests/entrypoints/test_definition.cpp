#include "entrypoints/definition.hpp"

#include <lapilli/test/check.hpp>

#include <fstream>
#include <iterator>

namespace anatomia::entrypoints {
namespace {
constexpr auto kDefinition = "fingerprint covers the effective traversal, rules and every entry";
LAPILLI_TEST(kDefinition) {
    for (const std::string name : {"market", "recovery"}) {
        std::ifstream input("07/structure-" + name + ".json", std::ios::binary);
        LAPILLI_CHECK(input.is_open());
        const auto oracle =
            lapilli::json::parse(std::string{std::istreambuf_iterator<char>{input}, {}});
        EntryPointManifest manifest;
        const auto empty = detail::definition_fingerprint(manifest);
        LAPILLI_CHECK(empty &&
                      *empty == oracle.at("graph").at("definitionFingerprint").get<std::string>());
        manifest.config.include.push_back({{}, {}, ".+", EntryClass::Explicit});
        manifest.config.traversal.max_depth = 1;
        for (const auto& raw : oracle.at("explicit").at("entries")) {
            const auto& s = raw.at("symbol");
            EntryPointSymbol symbol{{s.at("anchor").get<std::string>()},
                                    s.at("name").get<std::string>(),
                                    s.at("path").get<std::string>(),
                                    s.at("line").get<std::size_t>()};
            manifest.entries.push_back({raw.at("id").get<std::string>(),
                                        {EntryClass::Explicit},
                                        {EntryDetectorName::ExplicitConfig},
                                        symbol,
                                        {},
                                        raw.at("reasons").get<std::vector<std::string>>()});
        }
        LAPILLI_CHECK(!manifest.entries.empty());
        const auto explicit_hash = detail::definition_fingerprint(manifest);
        LAPILLI_CHECK(explicit_hash &&
                      *explicit_hash ==
                          oracle.at("rooted").at("definitionFingerprint").get<std::string>());
        manifest.entries.front().reasons.emplace_back("additional evidence");
        const auto modified = detail::definition_fingerprint(manifest);
        LAPILLI_CHECK(modified && *modified != *explicit_hash);
    }
}
} // namespace
} // namespace anatomia::entrypoints
