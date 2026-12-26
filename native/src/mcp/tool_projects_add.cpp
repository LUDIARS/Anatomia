#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_projects_add(const ToolContext& source, const Json& args) {
    if (!source.manager) return Unexpected{Error{std::string{detail::kManagerRequired}}};
    const auto name = detail::text(args, "name");
    if (!name) return Unexpected{name.error()};
    const auto root = detail::text(args, "rootPath");
    if (!root) return Unexpected{root.error()};
    if (root->contains('\0')) return Unexpected{Error{"rootPath must not contain null bytes"}};
    project::ProjectInput input;
    input.name = *name;
    input.root_path = *root;
    const auto added = source.manager->add_project(input);
    if (!added) return Unexpected{Error{added.error().message}};
    return Json{{"project", project::detail::project_json(*added)}};
}
} // namespace anatomia::mcp
