#include "spec/harden.hpp"
#include "spec/provider.hpp"

#include <lapilli/test/check.hpp>
namespace {
namespace spec = anatomia::spec;
constexpr auto kEvidence = "combine strongest scores by tier in insertion order and ratify a copy";
LAPILLI_TEST(kEvidence) {
    using anatomia::LinkEvidence;
    const std::vector<anatomia::Link> proposals{{{"a"}, "b", 0.75, LinkEvidence::Semantic, {}},
                                                {{"c"}, "d", 0.4, LinkEvidence::Structural, {}},
                                                {{"a"}, "b", 0.25, LinkEvidence::Structural, {}},
                                                {{"a"}, "b", 0.5, LinkEvidence::Structural, {}},
                                                {{"c"}, "d", 1, LinkEvidence::Explicit, {}}};
    const auto merged = spec::merge_links(proposals);
    LAPILLI_CHECK(merged.size() == 2 && merged[0].confidence == 0.5 &&
                  merged[1].evidence == LinkEvidence::Explicit);
    const auto combined = spec::combine_evidence(proposals);
    LAPILLI_CHECK(combined.size() == 2 && combined[0].confidence == 0.875 &&
                  combined[1].confidence == 1);
    const auto ratified =
        spec::harden_loop(combined, [](const auto& link) { return link.from.value == "a"; });
    LAPILLI_CHECK(ratified[0].ratified == true && !combined[0].ratified &&
                  ratified[0].confidence == 1);
    LAPILLI_CHECK(!ratified[1].ratified);
    LAPILLI_CHECK(spec::merge_links({}).empty());
}
constexpr auto kProvider =
    "keep original provider kind, embedded NUL and embedding failure category";
LAPILLI_TEST(kProvider) {
    using namespace anatomia::providers;
    const std::string message("bad\0reply", 9);
    std::optional<ProviderFailure> saved;
    const auto adapter = spec::adapt_embedding_client(
        [&](std::span<const std::string>) -> ProviderResult<std::vector<std::vector<double>>> {
            return anatomia::Unexpected(ProviderFailure{ProviderError::Response, message});
        },
        [&](const auto& error) { saved = error; });
    const auto result = adapter({});
    LAPILLI_CHECK(saved && saved->code == ProviderError::Response && saved->message == message);
    LAPILLI_CHECK(!result && result.error().code == spec::SpecError::EmbeddingFailed);
    LAPILLI_CHECK_EQ(spec::to_string(result.error()), message);
}
} // namespace
