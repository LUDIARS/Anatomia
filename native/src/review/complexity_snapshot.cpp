// @spec Function complexity comparison
#include "review/complexity_snapshot.hpp"

#include "frameworks/scan_text.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/json.hpp>

#include <algorithm>
#include <map>
#include <utility>

namespace anatomia::review {

ReviewResult<FunctionComplexitySnapshot> build_complexity_snapshot(
    std::string_view repo_path, std::span<const FunctionNode> functions,
    std::span<const supply::NodeMetrics> metrics) {
    std::map<AnchorId, std::size_t> values;
    for (const auto& metric : metrics) values.insert_or_assign(metric.anchor, metric.cyclomatic);
    FunctionComplexitySnapshot snapshot;
    for (const auto& fn : functions) {
        // A function without an identity never becomes a graph node, so it has no metric.
        if (!fn.id || fn.id->value.empty()) continue;
        const auto path = frameworks::scan::relative(repo_path, fn.source_range.file_path);
        const auto value = values.find(*fn.id);
        // Publishing a gap would read as a removed function.
        if (value == values.end())
            return Unexpected{ReviewFailure{
                ReviewError::Input, "Missing function complexity metric for \"" + fn.name + "\" (" +
                                        path + ":" + std::to_string(fn.source_range.start.line) +
                                        ")"}};
        // The body and the lines stay out, so the key survives an edit and a line shift.
        auto identity = Json::array({path, fn.enclosing_type.value_or(""), fn.name,
                                     fn.signature_shape.value_or(fn.signature)});
        if (fn.lexical_context && !fn.lexical_context->empty())
            identity.push_back(*fn.lexical_context);
        try {
            snapshot.functions.push_back(
                {.key = lapilli::crypto::sha256_hex(lapilli::json::stringify(identity)),
                 .structural_hash = fn.structural_hash,
                 .value = value->second});
        } catch (const lapilli::crypto::CryptoError& error) {
            return Unexpected{ReviewFailure{ReviewError::Digest, error.what()}};
        }
    }
    std::ranges::stable_sort(snapshot.functions, [](const auto& a, const auto& b) {
        using frameworks::scan::compare;
        if (const auto order = compare(a.key, b.key)) return order < 0;
        if (a.value != b.value) return a.value < b.value;
        return compare(a.structural_hash.value_or(""), b.structural_hash.value_or("")) < 0;
    });
    return snapshot;
}
} // namespace anatomia::review
