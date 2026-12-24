// Domain: domain-modeling
#pragma once

#include "common/expected.hpp"

#include <cstdint>
#include <string>
#include <string_view>

namespace anatomia::scenes {

enum class SceneError : std::uint8_t { Io, InvalidInput, Analysis };
// Return the stable diagnostic name for a scene operation failure.
[[nodiscard]] std::string_view to_string(SceneError error) noexcept;

// Carry the path or analysis diagnostic associated with a scene error.
struct SceneFailure {
    SceneError code;
    std::string message;
};
template <class T>
using SceneResult = Expected<T, SceneFailure>;

} // namespace anatomia::scenes
