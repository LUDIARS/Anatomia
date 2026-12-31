#pragma once

#include "cli/registry.hpp"
#include "common/js/node_path.hpp"
#include "common/types.hpp"

#include <lapilli/json.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::core {
struct AnalysisContext;
} // namespace anatomia::core

// Parts shared by the measuring commands.
namespace anatomia::cli::dev {

#ifdef _WIN32
namespace path = node_path::win32;
#else
namespace path = node_path::posix;
#endif

// A failure that ends the command, printed like the error object of a rejected main().
struct Failure {
    std::string message;
};
// Turn an escaping Failure into the command's diagnostic.
[[nodiscard]] Result guarded(const std::function<Result()>& run);
template <class T, class E>
[[nodiscard]] T unwrap(Expected<T, E> result) {
    if (!result) throw Failure{"Error: " + result.error().message};
    return std::move(*result);
}

// Every regular file below dir with one of the lowercase extensions, in the order of Node's
// recursive readdir. Nothing when any directory cannot be read.
[[nodiscard]] std::vector<std::string> list_files(std::string_view dir,
                                                  std::span<const std::string_view> extensions);

// The decoded text, or String(error) of the failed read.
[[nodiscard]] Expected<std::string, std::string> read_source(const std::string& file);

// A function and its rank among the functions of the same name, in source order.
struct RankedFunction {
    FunctionNode function;
    std::size_t occurrence = 0;
    // The normalized body from which the Anchor ID was derived.
    std::string normalized;
};
// Extract and hash the functions of one source. Those without a hash are left out.
[[nodiscard]] Expected<std::vector<RankedFunction>, std::string> ranked_functions(
    std::string_view source, Lang lang, const std::string& file);

// Edges leaving any node of the graph.
[[nodiscard]] std::size_t count_edges(const core::AnalysisContext& context);
[[nodiscard]] core::AnalysisContext analyze_quietly(std::string_view root);
// The reported part of a verdict: the outcome of each gate and the suggestion.
[[nodiscard]] lapilli::Json verdict_summary(const Verdict& verdict);
// n * (n - 1) / 2 in double precision.
[[nodiscard]] double pairs(std::size_t count) noexcept;
[[nodiscard]] double ratio(double part, double whole) noexcept;
// text.replace(/\s+/g, " ").trim()
[[nodiscard]] std::string collapse_spaces(std::string_view text);

} // namespace anatomia::cli::dev
