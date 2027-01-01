#pragma once

#include <cstdlib>
#include <optional>
#include <string>

#ifdef _WIN32
#include <memory>
#include <system_error>
#endif

namespace anatomia {

// Copy the value and preserve the distinction between unset and empty.
inline std::optional<std::string> read_environment_variable(const char* name) {
#ifdef _WIN32
    // Use the same Windows CRT accessor as Portus.
    char* buffer = nullptr;
    const auto error = ::_dupenv_s(&buffer, nullptr, name);
    const std::unique_ptr<char, decltype(&std::free)> value(buffer, &std::free);
    if (error != 0) {
        throw std::system_error(error, std::generic_category(), "reading environment variable");
    }
    if (value) return std::string(value.get());
#else
    if (const auto* value = std::getenv(name)) return std::string(value);
#endif
    return std::nullopt;
}

} // namespace anatomia
