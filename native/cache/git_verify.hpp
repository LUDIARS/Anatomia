#pragma once
#include "duplication.hpp"
#include <set>
#include "membership.hpp"
#include "../dag/target.hpp"

namespace anatomia::cache {
struct FileChange {
    std::string path;
    dag::TranslationUnit functions;
};

// Immutable analysis for a single complete, pinned C++ project. No card
// lookup, provider or disk snapshot is needed to parse and count functions.
class ProjectAnalysis {
    std::vector<dag::ScopedSource> scope;
    std::vector<dag::TranslationUnit> base;
    std::set<std::string> assigned;
    std::vector<CardQuery> cards;
    ProjectAnalysis()=default;
public:
    [[nodiscard]] static std::optional<ProjectAnalysis> build(
        std::span<const dag::ScopedSource>,std::span<const Membership>,
        const std::string& root,const std::string& model);
    [[nodiscard]] std::size_t files() const {return base.size();}
    [[nodiscard]] std::size_t functions() const;
    [[nodiscard]] std::optional<std::string> verify(
        std::string_view patch,std::string_view embed_model,const CardStore&) const;
};

// The caller supplies one immutable, complete analysis and its cache reader.
// Membership-only settings, no project rules, plans or external spec links.
// Missing evidence always means unavailable, never a passing verdict.
[[nodiscard]] std::optional<std::string> verify_git(
    std::span<const dag::ScopedSource> scope, std::string_view patch,
    std::span<const Membership> definitions, const std::string& root,
    const std::string& model, std::string_view embed_model, const CardStore& store);

// Shared renderer and cache gate for already validated independent functions.
[[nodiscard]] std::optional<std::string> evaluate(
    std::vector<FileChange> changes, std::span<const CardQuery> cards,
    std::string_view embed_model, const CardStore& store);
}
