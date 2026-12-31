#include "dag/measure.hpp"

#include "dag/extract.hpp"
#include "dag/hash.hpp"
#include "dag/normalize.hpp"
#include "dag/parser.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <tuple>

namespace anatomia::dag {
namespace {
using Found = std::optional<std::string>;
using Functions = std::vector<FunctionNode>;

Expected<Functions, DagDiagnostic> functions_of(std::u16string_view source, Lang lang,
                                                std::string_view file_path) {
    const auto tree = parse(source, lang);
    if (!tree) return Unexpected{tree.error()};
    return extract_functions(*tree, file_path);
}

Expected<std::string, DagDiagnostic> anchor_of(FunctionNode fn) {
    if (!fn.body_ast) return Unexpected{DagDiagnostic{DagError::MissingBody, fn.name}};
    auto id = assign_anchor_id(fn, normalize(*fn.body_ast));
    if (!id) return Unexpected{id.error()};
    return id->value;
}

std::string_view label(SameMeaningCase::Category category) {
    constexpr std::array<std::string_view, 3> kNames{"formatting", "comment", "local_rename"};
    return kNames.at(static_cast<std::size_t>(category));
}

double ratio(std::size_t part, double whole) {
    return whole == 0 ? 0 : static_cast<double>(part) / whole;
}

// Per-category outcomes in the order in which the categories first appear.
class Tally {
public:
    void count(std::string_view category, bool ok) {
        const auto same = [category](const auto& row) { return row.category == category; };
        auto row = std::ranges::find_if(rows_, same);
        if (row == rows_.end()) row = rows_.insert(row, CategoryReport{std::string{category}});
        ++row->total;
        ++(ok ? row->ok : row->wrong);
    }
    [[nodiscard]] std::vector<CategoryReport> take() { return std::move(rows_); }

private:
    std::vector<CategoryReport> rows_;
};

Expected<bool, DagDiagnostic> same_hash(std::string_view base, std::string_view variant) {
    const auto first = hash_snippet(base);
    if (!first) return Unexpected{first.error()};
    const auto second = hash_snippet(variant);
    if (!second) return Unexpected{second.error()};
    return *first == *second;
}
} // namespace

Expected<std::string, DagDiagnostic> hash_snippet(std::string_view source, Lang lang) {
    auto functions = functions_of(lapilli::text::to_utf16(source), lang, "<memory>");
    if (!functions) return Unexpected{functions.error()};
    if (functions->empty())
        return Unexpected{DagDiagnostic{DagError::NoFunction, "no function found in snippet"}};
    return anchor_of(std::move(functions->front()));
}

const FunctionNode* pick_function(std::span<const FunctionNode> functions,
                                  std::optional<std::string_view> name, std::size_t occurrence) {
    std::vector<const FunctionNode*> candidates;
    for (const auto& fn : functions)
        if (!name || name->empty() || fn.name == *name) candidates.push_back(&fn);
    std::ranges::stable_sort(candidates, {}, [](const FunctionNode* fn) {
        const auto& start = fn->source_range.start;
        return std::tuple{start.line, start.column};
    });
    return occurrence < candidates.size() ? candidates[occurrence] : nullptr;
}

Expected<std::optional<std::string>, DagDiagnostic> insert_body_comment(
    std::string_view source, Lang lang, std::optional<std::string_view> name,
    std::size_t occurrence, std::string_view comment) {
    auto text = lapilli::text::to_utf16(source);
    const auto functions = functions_of(text, lang, "<memory>");
    if (!functions) return Unexpected{functions.error()};
    const auto* fn = pick_function(*functions, name, occurrence);
    if (!fn) return Found{};
    if (!fn->body_ast) return Unexpected{DagDiagnostic{DagError::MissingBody, fn->name}};
    // Right after the opening brace of the body.
    const auto at = fn->body_ast->start_index + 1;
    if (at > text.size()) return Found{};
    text.insert(at, lapilli::text::to_utf16(" " + std::string{comment} + " "));
    return Found{lapilli::text::to_utf8(text)};
}

Expected<std::optional<std::string>, DagDiagnostic> hash_named_snippet(
    std::string_view source, Lang lang, std::optional<std::string_view> name,
    std::string_view file_path, std::size_t occurrence) {
    const auto functions = functions_of(lapilli::text::to_utf16(source), lang, file_path);
    if (!functions) return Unexpected{functions.error()};
    const auto* fn = pick_function(*functions, name, occurrence);
    if (!fn) return Found{};
    auto id = anchor_of(*fn);
    if (!id) return Unexpected{id.error()};
    return Found{std::move(*id)};
}

Expected<MeasureReport, DagDiagnostic> measure_corpus(std::span<const SameMeaningCase> same_meaning,
                                                      std::span<const StructureCase> structure,
                                                      std::span<const DistinctCase> distinct) {
    MeasureReport report;
    Tally tally;
    std::size_t invalidated = 0;
    for (const auto& sample : same_meaning) {
        const auto same = same_hash(sample.base, sample.variant);
        if (!same) return Unexpected{same.error()};
        if (!*same) ++invalidated;
        tally.count(label(sample.category), *same);
    }
    for (const auto& sample : structure) {
        const auto same = same_hash(sample.base, sample.variant);
        if (!same) return Unexpected{same.error()};
        if (*same) ++report.missed_structure_changes;
        tally.count("body_change", !*same);
    }
    lapilli::OrderedMap<std::string, std::string> owners;
    for (const auto& sample : distinct) {
        const auto hash = hash_snippet(sample.source);
        if (!hash) return Unexpected{hash.error()};
        const auto* owner = owners.get(*hash);
        // An owner with an empty name does not count, as in the Node version.
        if (owner && !owner->empty())
            report.collisions.emplace_back(*owner, sample.name);
        else
            owners.set(*hash, sample.name);
    }
    const auto count = static_cast<double>(distinct.size());
    report.false_invalidation_rate = ratio(invalidated, static_cast<double>(same_meaning.size()));
    report.false_collision_rate = ratio(report.collisions.size(), count * (count - 1) / 2);
    report.per_category = tally.take();
    report.total_same_meaning = same_meaning.size();
    report.total_distinct = distinct.size();
    return report;
}

} // namespace anatomia::dag
