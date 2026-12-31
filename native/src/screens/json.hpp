#pragma once

#include "common/types.hpp"
#include "screens/types.hpp"

namespace anatomia::screens {

// The ScreenGraph object of src/screens/types.ts in the key order of detectScreens().
[[nodiscard]] Json graph_json(const ScreenGraph& graph);
// Public spelling of the stack, such as "unity".
[[nodiscard]] std::string_view stack_name(ScreenStack stack);
// Public spelling of the screen kind, such as "dialog".
[[nodiscard]] std::string_view kind_name(ScreenKind kind);

} // namespace anatomia::screens
