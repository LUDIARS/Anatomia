#include "registry.hpp"

#include <iostream>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>

#include <stdio.h>
#endif

int main(int argc, char** argv) noexcept {
    try {
#ifdef _WIN32
        // Node writes UTF-8 bytes with LF, including when these streams are redirected.
        if (_setmode(_fileno(stdout), _O_BINARY) == -1 ||
            _setmode(_fileno(stderr), _O_BINARY) == -1)
            return 1;
#endif
        std::vector<std::string_view> args;
        for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
        if (!args.empty() && args.front() == "--version") {
            std::cout << ANATOMIA_APP_VERSION_MAJOR << '.' << ANATOMIA_APP_VERSION_MINOR << '.'
                      << ANATOMIA_APP_VERSION_PATCH << '\n';
            return 0;
        }
        const auto result = anatomia::cli::run(args);
        if (!result) {
            std::cerr << result.error().message << '\n';
            return result.error().exit_code;
        }
        std::cout << result->output << '\n';
        return result->exit_code;
    } catch (...) {
        std::cerr << "anatomia: unexpected internal error\n";
        return 1;
    }
}
