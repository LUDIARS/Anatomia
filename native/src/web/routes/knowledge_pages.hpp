#pragma once

#include <string>
#include <string_view>

namespace anatomia::web {

// The review page of the domain gates for one project.
[[nodiscard]] std::string domain_organization_page(std::string_view project);
// The canonical scene inventory with its explicit sync button.
[[nodiscard]] std::string scene_knowledge_page(std::string_view project);

} // namespace anatomia::web
