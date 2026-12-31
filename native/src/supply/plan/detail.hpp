#pragma once
#include "map/detail.hpp"
#include "supply/error.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <format>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace anatomia::supply::plan_detail {
using map::detail::compare;
using map::detail::Utf16Less;

// Keep every failure of a step behind the Expected boundary, with its original message.
template <class Operation>
    requires std::invocable<Operation>
[[nodiscard]] auto checked(SupplyError code, Operation&& operation) noexcept
    -> SupplyResult<std::invoke_result_t<Operation>> {
    try {
        return std::invoke(std::forward<Operation>(operation));
    } catch (const std::exception& error) {
        return Unexpected{SupplyFailure{code, error.what()}};
    }
}
template <class T, class E>
    requires requires(const E& error) { error.message; }
[[nodiscard]] T require(Expected<T, E> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}
template <class T>
[[nodiscard]] bool add_unique(std::vector<T>& out, T value) {
    if (std::ranges::contains(out, value)) return false;
    out.push_back(std::move(value));
    return true;
}
// toISOString().
[[nodiscard]] inline std::string iso(std::chrono::system_clock::time_point time) {
    return std::format("{:%FT%T}Z", std::chrono::floor<std::chrono::milliseconds>(time));
}
} // namespace anatomia::supply::plan_detail
