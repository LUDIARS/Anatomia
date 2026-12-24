// Domain: static-anatomy
#pragma once

#include "common/types.hpp"
#include "dag/error.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace anatomia::dag {

// A pair of snippets expected to keep the same Anchor ID.
struct SameMeaningCase {
    enum class Category { Formatting, Comment, LocalRename };
    Category category;
    std::string name;
    std::string base;
    std::string variant;
};

// A body edit expected to change the Anchor ID.
struct StructureCase {
    std::string name;
    std::string base;
    std::string variant;
};

// A single named sample in the collision corpus.
struct DistinctCase {
    std::string name;
    std::string source;
};

// Count matching and unexpected outcomes for one edit category.
struct CategoryReport {
    std::string category;
    std::size_t total = 0;
    std::size_t ok = 0;
    std::size_t wrong = 0;
};

// Keep the observed failure rates and the names of colliding functions.
struct MeasureReport {
    double false_invalidation_rate = 0;
    double false_collision_rate = 0;
    std::size_t missed_structure_changes = 0;
    std::vector<CategoryReport> per_category;
    std::size_t total_same_meaning = 0;
    std::size_t total_distinct = 0;
    std::vector<std::pair<std::string, std::string>> collisions;
};

// Hash the first extracted function, reporting a missing function as an error.
[[nodiscard]] Expected<std::string, DagDiagnostic> hash_snippet(std::string_view source,
                                                                Lang lang = Lang::Cpp);

// Borrowed from functions. Occurrence is zero-based in source order.
[[nodiscard]] const FunctionNode* pick_function(std::span<const FunctionNode> functions
                                                [[clang::lifetimebound]],
                                                std::optional<std::string_view> name = std::nullopt,
                                                std::size_t occurrence = 0);

// Insert a probe at the real body opening, returning no value for an absent target.
[[nodiscard]] Expected<std::optional<std::string>, DagDiagnostic> insert_body_comment(
    std::string_view source, Lang lang, std::optional<std::string_view> name = std::nullopt,
    std::size_t occurrence = 0, std::string_view comment = "/* anatomia-probe */");

// Reidentify a function after an edit and use its original path when hashing.
[[nodiscard]] Expected<std::optional<std::string>, DagDiagnostic> hash_named_snippet(
    std::string_view source, Lang lang, std::optional<std::string_view> name = std::nullopt,
    std::string_view file_path = "<memory>", std::size_t occurrence = 0);

// Compare same-meaning edits, structural edits and distinct functions independently.
[[nodiscard]] Expected<MeasureReport, DagDiagnostic> measure_corpus(
    std::span<const SameMeaningCase> same_meaning, std::span<const StructureCase> structure,
    std::span<const DistinctCase> distinct);

} // namespace anatomia::dag
