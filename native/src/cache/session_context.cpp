#include "session_context.hpp"

namespace anatomia::cache {
namespace {
// ANATOMIA_ALLOW_GLOBAL: Per-thread routing for the active transcript logger only.
thread_local std::optional<std::string> session_id;
} // namespace

detail::SessionScope::SessionScope(std::optional<std::string_view> session)
    : previous_(session_id) {
    auto trimmed = lapilli::text::js_trim(session.value_or(""));
    if (!trimmed.empty()) session_id = std::move(trimmed);
}

detail::SessionScope::~SessionScope() { session_id = std::move(previous_); }

std::optional<std::string> current_session() { return session_id; }
} // namespace anatomia::cache
