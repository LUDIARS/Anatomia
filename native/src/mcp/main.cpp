// Domain: delivery-surface
#include "registry.hpp"

#include <iostream>
#include <string_view>

int main(int argc, char** argv) noexcept {
    try {
        const std::string_view name = argc > 1 ? argv[1] : "";
        if (name == "--version") {
            std::cout << ANATOMIA_APP_VERSION_MAJOR << '.' << ANATOMIA_APP_VERSION_MINOR << '.'
                      << ANATOMIA_APP_VERSION_PATCH << '\n';
            return 0;
        }
        // G0 exercises the tool table directly. Stdio transport belongs to 01's third PR.
        const auto* tool = anatomia::mcp::find_tool(name);
        if (tool == nullptr) {
            std::cerr << "native ではまだ\n";
            return 2;
        }
        const auto result = tool->invoke({}, lapilli::Json::object());
        if (!result) {
            std::cerr << result.error().message << '\n';
            return result.error().exit_code;
        }
        return 0;
    } catch (...) {
        std::cerr << "anatomia-mcp: unexpected internal error\n";
        return 1;
    }
}
