#include "domains/retune/llm.hpp"

#include "common/js/object.hpp"
#include "domains/core/error.hpp"
#include "domains/retune/json_diagnostic.hpp"

#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <cstddef>
#include <exception>
#include <utility>

namespace anatomia::domains::retune {

std::string strip_fence(std::string_view text) {
    const auto trimmed = lapilli::text::js_trim(text);
    constexpr std::string_view kFence = "```";
    if (trimmed.size() < 2 * kFence.size() || !trimmed.starts_with(kFence) ||
        !trimmed.ends_with(kFence))
        return trimmed;
    auto inner =
        std::string_view(trimmed).substr(kFence.size(), trimmed.size() - 2 * kFence.size());
    if (inner.starts_with("json")) inner.remove_prefix(4);
    return lapilli::text::js_trim(inner);
}

// Only count the first opening delimiter and its mate outside of quoted strings.
std::string extract_json(std::string_view text) {
    const auto stripped = strip_fence(text);
    const auto start = stripped.find_first_of("{[");
    if (start == std::string::npos) return stripped;
    const char open = stripped[start];
    std::size_t depth = 0;
    bool quoted = false;
    bool escape = false;
    for (std::size_t i = start; i < stripped.size(); ++i) {
        const char ch = stripped[i];
        if (quoted) {
            if (escape)
                escape = false;
            else if (ch == '\\')
                escape = true;
            else if (ch == '"')
                quoted = false;
        } else if (ch == '"')
            quoted = true;
        else if (ch == open)
            ++depth;
        else if (ch == (open == '{' ? '}' : ']') && --depth == 0)
            return stripped.substr(start, i - start + 1);
    }
    return stripped.substr(start);
}

Expected<Json, RetuneDiagnostic> call_llm_json(const LLMClient& llm,
                                               std::string_view prompt) noexcept {
    try {
        const auto raw = llm(prompt);
        if (!raw) return Unexpected(RetuneDiagnostic{RetuneError::Provider, raw.error().message});
        const auto text = extract_json(*raw);
        try {
            auto json = lapilli::json::parse(text);
            js::order_keys(json);
            return json;
        } catch (const lapilli::json::JsonError& error) {
            const auto reason = error.kind() == lapilli::json::JsonErrorKind::invalid
                                    ? detail::syntax_error(text, error.what())
                                    : std::string(error.what());
            return Unexpected(RetuneDiagnostic{
                RetuneError::InvalidJson,
                "retune LLM returned non-JSON output: SyntaxError: " + reason +
                    "\n--- raw (first 500 chars) ---\n" + lapilli::text::js_slice(*raw, 0, 500)});
        }
    } catch (const std::exception& error) {
        return Unexpected(RetuneDiagnostic{RetuneError::Provider, error.what()});
    } catch (...) {
        return Unexpected(RetuneDiagnostic{RetuneError::Provider, "retune completion failed"});
    }
}

std::vector<Json> as_array(const Json& value) {
    if (value.is_null()) return {};
    if (value.is_array()) return value.get<std::vector<Json>>();
    return {value};
}

} // namespace anatomia::domains::retune
