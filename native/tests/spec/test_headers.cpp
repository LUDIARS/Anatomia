// Domain: spec-linkage
#include "spec/cache.hpp"
#include "spec/embed_cache.hpp"
#include "spec/error.hpp"
#include "spec/explicit.hpp"
#include "spec/harden.hpp"
#include "spec/parse.hpp"
#include "spec/persist.hpp"
#include "spec/ratify.hpp"
#include "spec/semantic.hpp"
#include "spec/stability.hpp"
#include "spec/structural.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace anatomia::spec {
namespace {

using ParseResult = Expected<std::vector<SpecClause>, knowledge::OkfDiagnostic>;
using LinksResult = Expected<std::vector<Link>, SpecDiagnostic>;
static_assert(std::same_as<SpecLinkCache, cache::ICacheStore>);
static_assert(std::same_as<CachedVector, cache::CachedVector>);
static_assert(requires(std::span<const std::string> paths, std::span<SpecClause> clauses,
                       const EmbeddingClient& embed, std::shared_ptr<cache::ICacheStore> store,
                       const RatifyLinkRequest& request, const LinkStabilityState& stability) {
    { parse_md_text("body", "spec/a.md") } noexcept -> std::same_as<ParseResult>;
    { parse_md_file("spec/a.md") } noexcept -> std::same_as<ParseResult>;
    { parse_spec_files(paths) } noexcept -> std::same_as<ParseResult>;
    { find_explicit_links(clauses, paths) } noexcept -> std::same_as<LinksResult>;
    { find_structural_links(clauses, paths) } noexcept -> std::same_as<LinksResult>;
    { find_semantic_links(clauses, paths, embed) } -> std::same_as<LinksResult>;
    { cached_embedding_client(embed, store, "model") } -> std::same_as<EmbeddingClient>;
    { combine_evidence(request.links) } -> std::same_as<std::vector<Link>>;
    { load_ratified_links("repo") } noexcept -> std::same_as<LinksResult>;
    { ratify_link(request) } -> std::same_as<Expected<RatifyLinkResult, SpecLinkRatifyError>>;
    {
        promotion_candidates(stability, request.links)
    } -> std::same_as<Expected<std::vector<PromotionCandidate>, SpecDiagnostic>>;
});

constexpr auto kLinkSnapshot = "cache results own the clauses and links borrowed by ratification";
LAPILLI_TEST(kLinkSnapshot) {
    SpecLinkResult live;
    live.spec_clauses.emplace_back().id = "clause";
    auto& link = live.links.emplace_back();
    link.to = live.spec_clauses.front().id;
    link.ratified = false;
    const auto saved = live;
    const RatifyLinkRequest request{"repo", "symbol", "clause", saved.links, saved.spec_clauses};
    live.links.clear();
    live.spec_clauses.clear();
    LAPILLI_CHECK_EQ(request.links.data(), saved.links.data());
    LAPILLI_CHECK_EQ(request.spec_clauses.data(), saved.spec_clauses.data());
    LAPILLI_CHECK_EQ(request.links.front().to, request.spec_clauses.front().id);
    LAPILLI_CHECK(!request.links.front().ratified.value());
    LAPILLI_CHECK(!request.spec_clauses.front().explicit_id.has_value());
}

} // namespace
} // namespace anatomia::spec
