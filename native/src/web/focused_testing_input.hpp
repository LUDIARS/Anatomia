#pragma once

#include "common/expected.hpp"
#include "domains/focused_testing/focused_testing.hpp"

#include <lapilli/json.hpp>

#include <string>
#include <vector>

namespace anatomia::web {

// Check the focusedTesting member of a request. The error is the message Node answers.
[[nodiscard]] Expected<std::vector<domains::focused_testing::DomainFocusPolicy>, std::string>
parse_focused_testing_input(const lapilli::Json& value);

} // namespace anatomia::web
