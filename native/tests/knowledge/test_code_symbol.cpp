#include "cases.hpp"
#include "common/js/node_path.hpp"
#include "common/js/text.hpp"
#include "context/load_context.hpp"
#include "knowledge/generation.hpp"

#include <algorithm>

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

constexpr auto kNativeSymbols =
    "match all eleven fields returned by the public code symbol resolver";
LAPILLI_TEST(kNativeSymbols) {
    const auto fixture = cases::node_fixture();
    LAPILLI_CHECK_EQ(fixture.at("market").size() + fixture.at("recovery").size(), 30U);
    for (const std::string name : {"market", "recovery"}) {
        const auto ctx = tests::context::load_context("../context/" + name + ".json");
        LAPILLI_CHECK(ctx);
        const auto& expected = fixture.at(name);
        LAPILLI_CHECK_EQ(expected.size(), ctx->functions.size());
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const auto& fn = ctx->functions[i];
            const CodeSymbolSource source{fn.id, fn.name, fn.signature, fn.signature_shape,
                                          fn.source_range};
            const auto result = describe_code_symbol(name, ctx->repo_path, source, "git:a");
            LAPILLI_CHECK(result);
            const Json object = {{"anchorId", result->anchor_id},
                                 {"symbolId", result->symbol_id},
                                 {"language", result->language},
                                 {"qualifiedName", result->qualified_name},
                                 {"sourcePath", result->source_path},
                                 {"startLine", result->start_line},
                                 {"endLine", result->end_line},
                                 {"signature", result->signature},
                                 {"signatureShape", result->signature_shape},
                                 {"sourceRevision", result->source_revision},
                                 {"contentFingerprint", result->content_fingerprint}};
            LAPILLI_CHECK_EQ(object, expected.at(i).at("evidence"));
        }
    }
}

constexpr auto kRealPaths = "check paths and lowercase extensions from both Node snapshots";
LAPILLI_TEST(kRealPaths) {
    const auto fixture = cases::node_fixture();
    for (const std::string name : {"market", "recovery"}) {
        const auto ctx = lapilli::json::parse(cases::read_bytes("../context/" + name + ".json"));
        const auto& controls = fixture.at(name);
        LAPILLI_CHECK_EQ(ctx.at("functions").size(), controls.size());
        for (std::size_t i = 0; i < controls.size(); ++i) {
            const auto& input = ctx.at("functions").at(i);
            auto path = node_path::posix::relative(
                ctx.at("repoPath").get<std::string>(),
                input.at("sourceRange").at("filePath").get<std::string>());
            LAPILLI_CHECK(path);
            std::ranges::replace(*path, '\\', '/');
            const auto ext = js::to_lower(node_path::posix::extname(*path));
            LAPILLI_CHECK(ext);
            LAPILLI_CHECK_EQ(*path, controls.at(i).at("path").get<std::string>());
            LAPILLI_CHECK_EQ(*ext, controls.at(i).at("extension").get<std::string>());
        }
    }
}
} // namespace
} // namespace anatomia::knowledge
