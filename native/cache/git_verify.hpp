#pragma once
#include "duplication.hpp"
#include "membership.hpp"
#include "../dag/target.hpp"

namespace anatomia::cache {
struct FileChange {
    std::string path;
    dag::TranslationUnit functions;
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
