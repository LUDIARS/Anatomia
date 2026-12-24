#pragma once

#include "dynamic/types.hpp"

#include <optional>

namespace anatomia::dynamic::detail {

// The record filter and the ring buffer inspect the same tags even on extended wire objects.
struct EventFields {
    TraceEventType type;
    double frame;
    std::string anchor;
    double time;
};

// Return no fields for a tag that the JSONL reader would discard.
[[nodiscard]] std::optional<EventFields> fields(const TraceEvent& event);

} // namespace anatomia::dynamic::detail
