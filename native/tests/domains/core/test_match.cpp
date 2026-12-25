#include "domains/core/matcher.hpp"
#include "domains/core/presets.hpp"
#include "domains/core/provider.hpp"

#include <lapilli/test/check.hpp>
namespace {
namespace dom = anatomia::domains;
constexpr auto kMeta =
    "an AST wildcard can absorb children only between a matching prefix and suffix";
LAPILLI_TEST(kMeta) {
    anatomia::AstNode meta;
    meta.text = "ANATOMIA_META_X";
    meta.is_named = true;
    auto dots = meta;
    dots.text = "ANATOMIA_DOTS";
    anatomia::AstNode pattern;
    pattern.type = "arguments";
    pattern.children = {&meta, &dots, &meta};
    auto first = meta;
    first.text = "hello";
    auto other = first;
    other.text = "world";
    auto code = pattern;
    code.children = {&first, &other, &first};
    const auto result = dom::match_template_ast(pattern, code);
    LAPILLI_CHECK(result && result->bindings.has("$X"));
    LAPILLI_CHECK_EQ(*result->bindings.get("$X"), "hello");
    code.children = {&first, &other};
    LAPILLI_CHECK(!dom::match_template_ast(pattern, code));
    LAPILLI_CHECK(!dom::is_metavar(" ANATOMIA_META_lower "));
}
constexpr auto kPreset =
    "compile presets including the zero cap, nested layer ordering and missing parameters";
LAPILLI_TEST(kPreset) {
    const auto layers = dom::layer_dependency_direction({{"a", "b", "c"}});
    LAPILLI_CHECK_EQ(std::get<anatomia::Predicate::And>(layers.value).children.size(), 3U);
    const auto cap =
        dom::build_preset_predicate("couplingCap", {{"targetPattern", "x"}, {"maxFanIn", 0}});
    LAPILLI_CHECK(cap && std::get<anatomia::Predicate::FanInCap>(cap->value).max == 0);
    LAPILLI_CHECK(!dom::build_preset_predicate("couplingCap", {{"targetPattern", "x"}}));
    LAPILLI_CHECK(!dom::build_preset_predicate("missing", {}));
}
constexpr auto kCompletion = "preserve provider type and NUL in domain completion errors";
LAPILLI_TEST(kCompletion) {
    using namespace anatomia::providers;
    std::optional<ProviderFailure> failure;
    const std::string reason("x\0y", 3);
    const auto adapter = dom::adapt_completion_client(
        [&](std::string_view) -> ProviderResult<std::string> {
            return anatomia::Unexpected(ProviderFailure{ProviderError::Process, reason});
        },
        [&](const auto& problem) { failure = problem; });
    const auto result = adapter("local input");
    LAPILLI_CHECK(!result && failure && failure->code == ProviderError::Process);
    LAPILLI_CHECK_EQ(dom::to_string(result.error()), reason);
    LAPILLI_CHECK(result.error().code == dom::DomainError::CompletionFailed);
}
} // namespace
