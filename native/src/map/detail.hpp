#pragma once
#include "common/js/text.hpp"
#include "map/types.hpp"

#include <concepts>
#include <exception>
#include <functional>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace anatomia::map::detail {
// Keep conversion, I/O and dependency exceptions behind the Expected boundary.
template <class Operation, class... Inputs>
    requires std::invocable<Operation, Inputs...>
[[nodiscard]] auto checked(Operation&& operation, Inputs&&... inputs) noexcept
    -> MapResult<std::invoke_result_t<Operation, Inputs...>> {
    try {
        return std::invoke(std::forward<Operation>(operation), std::forward<Inputs>(inputs)...);
    } catch (const std::bad_alloc&) {
        return Unexpected{MapError{MapErrorCode::ResourceLimit, {}}};
    } catch (const std::exception& error) {
        return Unexpected{MapError{MapErrorCode::Lookup, error.what()}};
    } catch (...) {
        return Unexpected{MapError{MapErrorCode::Lookup, {}}};
    }
}
template <class T>
[[nodiscard]] T require(MapResult<T> result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(result).value();
}
template <class T>
[[nodiscard]] T text_value(Expected<T, js::TextError> result) {
    if (!result) throw std::runtime_error(std::string(js::to_string(result.error())));
    return std::move(result).value();
}
} // namespace anatomia::map::detail
