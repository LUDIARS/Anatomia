#include "registry.hpp"

#include <iostream>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <lapilli/text.hpp>

#include <fcntl.h>
#include <io.h>

#include <stdio.h>
#include <string>
#endif

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) noexcept {
#else
int main(int argc, char** argv) noexcept {
#endif
    try {
#ifdef _WIN32
        // Node writes UTF-8 bytes with LF, including when these streams are redirected.
        if (_setmode(_fileno(stdout), _O_BINARY) == -1 ||
            _setmode(_fileno(stderr), _O_BINARY) == -1)
            return 1;
#endif
        std::vector<std::string_view> args;
#ifdef _WIN32
        // The CRT's narrow argv uses a code page. Keep the original UTF-16 command line.
        std::vector<std::string> utf8_args;
        for (int i = 1; i < argc; ++i) {
            const std::wstring_view arg(argv[i]);
            utf8_args.push_back(lapilli::text::to_utf8(std::u16string(arg.begin(), arg.end())));
        }
        args.assign(utf8_args.begin(), utf8_args.end());
#else
        for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);
#endif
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
