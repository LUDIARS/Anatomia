#include "mcp/session.hpp"
#include "obs/vestigium.hpp"
#include "project/manager.hpp"
#include "project/paths.hpp"
#include "project/registry.hpp"

#include <algorithm>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>

#include <stdio.h>
#endif

namespace {
using anatomia::project::ProjectManager;
using anatomia::project::ProjectResult;

// The last component of the path, or "project" when nothing of it survives in a slug.
ProjectResult<std::string> project_name(std::string_view path) {
    const auto end = path.find_last_not_of("/\\");
    path = path.substr(0, end == std::string_view::npos ? 0 : end + 1);
    const auto slash = path.find_last_of("/\\");
    auto name =
        anatomia::project::slug(slash == std::string_view::npos ? path : path.substr(slash + 1));
    if (name && name->empty()) return std::string{"project"};
    return name;
}

// An empty registry starts with the working directory, so that a server for one repository
// needs no setup.
ProjectResult<ProjectManager> open_projects() {
    auto manager = ProjectManager::load();
    if (!manager || !manager->list().empty()) return manager;
    const auto cwd = anatomia::project::path::resolve(".");
    if (!cwd)
        return anatomia::Unexpected{anatomia::project::ProjectError{
            std::string{anatomia::node_path::to_string(cwd.error())}}};
    const auto name = project_name(*cwd);
    if (!name) return anatomia::Unexpected{name.error()};
    anatomia::project::ProjectInput input;
    input.name = *name;
    input.root_path = *cwd;
    const auto added = manager->add_project(input);
    if (!added) return anatomia::Unexpected{added.error()};
    return manager;
}

int run() {
    auto manager = open_projects();
    if (!manager) {
        std::cerr << manager.error().message << '\n';
        return 1;
    }
    anatomia::obs::init_vestigium({.capture_console = false});
    const anatomia::mcp::ToolContext context{.manager = &*manager};
    anatomia::mcp::serve(anatomia::mcp::Session{context}, std::cin, std::cout);
    anatomia::obs::vg_shutdown();
    return std::cout ? 0 : 1;
}
} // namespace

int main(int argc, char** argv) noexcept {
    try {
#ifdef _WIN32
        // Apply the byte-stream contract to version output and errors as well as MCP messages.
        if (_setmode(_fileno(stdin), _O_BINARY) == -1 ||
            _setmode(_fileno(stdout), _O_BINARY) == -1 ||
            _setmode(_fileno(stderr), _O_BINARY) == -1)
            return 1;
#endif
        const std::vector<std::string_view> args(argv, argv + argc);
        if (args.size() > 1 && args.at(1) == "--version") {
            std::cout << ANATOMIA_APP_VERSION_MAJOR << '.' << ANATOMIA_APP_VERSION_MINOR << '.'
                      << ANATOMIA_APP_VERSION_PATCH << '\n';
            return 0;
        }
        return run();
    } catch (...) {
        std::cerr << "anatomia-mcp: unexpected internal error\n";
        return 1;
    }
}
