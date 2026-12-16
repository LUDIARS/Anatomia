#include "source.hpp"

#include <iostream>
#include <iterator>

namespace {
std::string_view reason(anatomia::dag::SourceError error) {
    using enum anatomia::dag::SourceError;
    switch (error) {
    case encoding: return "invalid UTF-8 or embedded NUL";
    case size: return "input too large";
    case parser: return "Tree-sitter failure";
    case syntax: return "syntax error";
    case no_body: return "no function definition";
    case multiple: return "multiple function definitions";
    case unsupported: return "unsupported syntax";
    case depth: return "depth limit";
    case digest: return "digest failure";
    }
    return "unknown error";
}
}

int main(int argc, char** argv) {
    const std::string_view option = argc > 2 ? argv[2] : "";
    const bool list = argc == 3 && option == "--list";
    const bool query = argc == 4 && (option == "--find" || option == "--qualified" ||
                                     option == "--select") && *argv[3];
    if ((argc != 2 && !list && !query) || !*argv[1]) {
        std::cerr << "usage: anatomia_anchor path [--list | --find name | --qualified name | --select name] < source.cpp\n";
        return 2;
    }
    const std::string source{std::istreambuf_iterator<char>{std::cin}, {}};
    if (std::cin.bad()) return 2;
    using namespace anatomia::dag;
    if (argc == 2) {
        const auto result = anchor_source(source, argv[1]);
        if (!result) {
            std::cerr << "source rejected (" << reason(result.error()) << ")\n";
            return 1;
        }
        std::cout << result->anchors.id << '\n';
    } else {
        const auto unit = anchor_unit(source, argv[1]);
        if (!unit) {
            std::cerr << "source rejected (" << reason(unit.error()) << ")\n";
            return 1;
        }
        if (list) {
            for (const auto& fn : *unit) std::cout << fn.anchors.id << '\n';
        } else {
            const auto mode = option == "--find" ? Lookup::find : Lookup::qualified;
            const auto matches = lookup(*unit, argv[3], mode);
            if (!matches) {
                std::cerr << "lookup rejected (" << reason(matches.error()) << ")\n";
                return 1;
            }
            if (option == "--select" && matches->size() != 1) {
                std::cerr << (matches->empty() ? "unknown name" : "ambiguous name") << '\n';
                return 1;
            }
            for (const auto index : *matches) std::cout << (*unit)[index].anchors.id << '\n';
        }
    }
    return std::cout ? 0 : 2;
}
