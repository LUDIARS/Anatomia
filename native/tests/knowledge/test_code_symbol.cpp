#include "cases.hpp"
#include "context/load_context.hpp"
#include "knowledge/generation.hpp"

namespace anatomia::knowledge {
namespace {
constexpr auto kSymbols = "match symbol metadata for both Node AnalysisContext snapshots";
LAPILLI_TEST(kSymbols) {
    const auto fixtures = cases::node_fixture();
    for (const std::string name : {"market", "recovery"}) {
        const auto context = tests::context::load_context("../context/" + name + ".json");
        LAPILLI_CHECK(context);
        const auto& expected = fixtures.at(name);
        LAPILLI_CHECK_EQ(context->functions.size(), expected.size());
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const auto& fn = context->functions[i];
            const CodeSymbolSource source{fn.id, fn.name, fn.signature, fn.signature_shape,
                                          fn.source_range};
            const auto& input = expected.at(i);
            const auto& evidence = input.at("evidence");
            const auto result =
                detail::symbol_metadata(source, input.at("path").get<std::string>(),
                                        input.at("extension").get<std::string>(), "git:a");
            LAPILLI_CHECK(result);
            LAPILLI_CHECK_EQ(result->anchor_id, evidence.at("anchorId").get<std::string>());
            LAPILLI_CHECK_EQ(result->language, evidence.at("language").get<std::string>());
            LAPILLI_CHECK_EQ(result->qualified_name,
                             evidence.at("qualifiedName").get<std::string>());
            LAPILLI_CHECK_EQ(result->source_path, evidence.at("sourcePath").get<std::string>());
            LAPILLI_CHECK_EQ(result->start_line, evidence.at("startLine").get<std::size_t>());
            LAPILLI_CHECK_EQ(result->end_line, evidence.at("endLine").get<std::size_t>());
            LAPILLI_CHECK_EQ(result->signature, evidence.at("signature").get<std::string>());
            LAPILLI_CHECK_EQ(result->signature_shape,
                             evidence.at("signatureShape").get<std::string>());
            LAPILLI_CHECK_EQ(result->source_revision,
                             evidence.at("sourceRevision").get<std::string>());
            LAPILLI_CHECK_EQ(result->content_fingerprint,
                             evidence.at("contentFingerprint").get<std::string>());
        }
    }
}

constexpr auto kFallback = "signature fallback preserves empty strings and rejects missing anchors";
LAPILLI_TEST(kFallback) {
    CodeSymbolSource source;
    source.name = "entry";
    const auto missing = detail::symbol_metadata(source, "entry", "", "rev");
    LAPILLI_CHECK(!missing);
    LAPILLI_CHECK_EQ(missing.error().message, "analyzed function has no anchor: entry");
    source.id = AnchorId{"a"};
    const auto bare = detail::symbol_metadata(source, "entry", "", "rev");
    LAPILLI_CHECK(bare);
    LAPILLI_CHECK_EQ(bare->language, "unknown");
    LAPILLI_CHECK_EQ(bare->signature_shape, "entry");
    source.signature_shape = "shape";
    const auto shape = detail::symbol_metadata(source, "entry.hpp", ".hpp", "rev");
    LAPILLI_CHECK(shape);
    LAPILLI_CHECK_EQ(shape->signature, "shape");
    LAPILLI_CHECK_EQ(shape->language, "cpp");
    source.signature = "";
    const auto explicit_empty = detail::symbol_metadata(source, "entry.mjs", ".mjs", "rev");
    LAPILLI_CHECK(explicit_empty && explicit_empty->signature.empty());
    LAPILLI_CHECK_EQ(explicit_empty->language, "mjs");
}
} // namespace
} // namespace anatomia::knowledge
