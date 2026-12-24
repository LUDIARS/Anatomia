// Domain: platform-foundation
#pragma once

#include "common/expected.hpp"

#include <lapilli/ordered.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::js {

// Execution limits are distinguishable from syntax errors and ordinary misses.
enum class RegexErrorCode : std::uint8_t {
    InvalidPattern,
    InvalidFlags,
    Timeout,
    ResourceLimit,
    ExecutionFailed,
};

// Stable diagnostic label with static storage.
[[nodiscard]] std::string_view to_string(RegexErrorCode code) noexcept;

// Keep the reason available even after the input pattern goes out of scope.
struct RegexError {
    RegexErrorCode code;
    // For syntax errors, the complete Node 22 Error.message, including the pattern and flags.
    // Domain-specific advice (e.g. for inline flags) belongs to the caller.
    std::string message;
};

// A missing capture is undefined, distinct from a group that matched the empty string.
using RegexCapture = std::optional<std::u16string>;

// Own the exact UTF-16 units. A non-Unicode match can contain just half of a surrogate pair.
struct RegexMatch {
    // Offset in UTF-16 code units from the start of the input.
    std::size_t index = 0;
    // The complete match is separate from numbered captures, which start at group 1.
    std::u16string text;
    std::vector<RegexCapture> captures;
    lapilli::OrderedMap<std::string, RegexCapture> groups;
};

// Thread-safety: thread-compatible. Each instance owns its lastIndex. No concurrent use.
// Inputs are borrowed UTF-8 for the duration of each call. No views escape into the result.
class Regex {
public:
    // The pattern excludes literal delimiters. New expressions start with lastIndex zero.
    [[nodiscard]] static Expected<Regex, RegexError> compile(std::string_view pattern,
                                                             std::string_view flags = {}) noexcept;

    Regex(const Regex&) = delete;
    Regex& operator=(const Regex&) = delete;
    Regex(Regex&&) noexcept;
    Regex& operator=(Regex&& other) noexcept;
    ~Regex() noexcept;

    // UTF-16 offset used by global and sticky expressions.
    [[nodiscard]] std::size_t last_index() const noexcept;
    // Set to zero before reusing a global expression with another input.
    void set_last_index(std::size_t index) noexcept;
    // Shares exec's lastIndex behavior. A miss yields a successful false.
    [[nodiscard]] Expected<bool, RegexError> test(std::string_view input) noexcept;
    // With g/y, set lastIndex to the match end or reset it to zero on a miss (nullopt).
    // As in JS, an empty match does not advance the cursor beyond its start.
    [[nodiscard]] Expected<std::optional<RegexMatch>, RegexError> exec(
        std::string_view input) noexcept;

    using Replacer = std::function<std::u16string(const RegexMatch&)>;
    // Expand JS substitution patterns, replacing all matches for g.
    [[nodiscard]] Expected<std::u16string, RegexError> replace(
        std::string_view input, std::string_view replacement) noexcept;
    // Use literal callback results. The callback and match are borrowed during the call only.
    [[nodiscard]] Expected<std::u16string, RegexError> replace(std::string_view input,
                                                               const Replacer& replacer) noexcept;

    // Includes the separator's captures and leaves the original lastIndex unchanged.
    [[nodiscard]] Expected<std::vector<RegexCapture>, RegexError> split(
        std::string_view input, std::uint32_t limit = UINT32_MAX) const noexcept;

private:
    struct Impl;
    explicit Regex(std::unique_ptr<Impl> impl) noexcept;
    std::unique_ptr<Impl> impl_;
};

} // namespace anatomia::js
