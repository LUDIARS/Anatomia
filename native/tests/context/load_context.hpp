// Domain: static-anatomy
#pragma once

#include "common/expected.hpp"
#include "core/analyze.hpp"

#include <cstdint>
#include <filesystem>
#include <string_view>

namespace anatomia::tests::context {

enum class ContextError : std::uint8_t { Read, Limit, InvalidJson, InvalidContext, Resource };

// Describe a fixture failure without including file contents.
[[nodiscard]] constexpr std::string_view to_string(ContextError error) noexcept {
    switch (error) {
        case ContextError::Read: return "cannot read context";
        case ContextError::Limit: return "context exceeds input limits";
        case ContextError::InvalidJson: return "invalid context JSON";
        case ContextError::InvalidContext: return "invalid AnalysisContext";
        case ContextError::Resource: return "context allocation failed";
    }
    return "unknown context error";
}

using ContextResult = Expected<core::AnalysisContext, ContextError>;

// Test-only. Paths stored inside the snapshot stay relative to the original repository.
[[nodiscard]] ContextResult parse_context(std::string_view bytes) noexcept;
// Read a bounded snapshot and return an owning context independent of the file.
[[nodiscard]] ContextResult load_context(const std::filesystem::path& path) noexcept;

} // namespace anatomia::tests::context
