#pragma once

#include "entrypoints/types.hpp"

#include <array>

namespace anatomia::entrypoints::detail {
inline constexpr std::array<std::string_view, 8> kClasses{
    "process",   "http-route",          "cli-command", "event-handler",
    "scheduled", "framework-lifecycle", "screen",      "explicit"};
inline constexpr std::array<std::string_view, 9> kDetectors{
    "explicit-config", "explicit-annotation", "process-main",        "http-route", "cli-command",
    "event-handler",   "scheduled",           "framework-lifecycle", "screen"};
inline constexpr std::array<std::string_view, 7> kEdges{
    "calls", "depends", "reads", "writes", "implements", "overrides", "includes"};
inline constexpr std::array<std::string_view, 3> kDiagnostics{"max-depth", "no-entry-detected",
                                                              "config-invalid"};
inline constexpr std::array<std::string_view, 4> kReasons{
    "abstract-no-impl", "external-type", "unresolved-receiver", "no-local-candidate"};

// Recover the TS spelling for sorting and rendering an entry's classes.
[[nodiscard]] inline std::string_view class_name(EntryClass kind) {
    return kClasses.at(static_cast<std::size_t>(kind));
}
// Explain why static resolution dropped a call.
[[nodiscard]] inline std::string_view reason_name(UnresolvedReason reason) {
    return kReasons.at(static_cast<std::size_t>(reason));
}
// Resolve a user-facing class name from an annotation or JSON rule.
[[nodiscard]] inline std::optional<EntryClass> class_for(std::string_view name) {
    for (std::size_t i = 0; i < kClasses.size(); ++i)
        if (kClasses.at(i) == name) return static_cast<EntryClass>(i);
    return std::nullopt;
}
} // namespace anatomia::entrypoints::detail
