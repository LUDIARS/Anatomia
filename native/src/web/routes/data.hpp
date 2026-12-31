#pragma once

#include "dynamic/viz/trace_source.hpp"

namespace anatomia::web {

// The recording behind /api/trace/*. A server without one answers with empty lenses.
struct TraceState {
    dynamic::RecordedTraceSource source{{}};
};

} // namespace anatomia::web
