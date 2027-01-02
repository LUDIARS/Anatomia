#pragma once

#include "augur/plan.hpp"

namespace anatomia::web {

// Held by the server. Without a runner the route starts the CLI from the Augur checkout.
struct TestSuggestionState {
    augur::Runner runner;
};

} // namespace anatomia::web
