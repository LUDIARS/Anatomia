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
    if (argc != 2 || !*argv[1]) {
        std::cerr << "usage: anatomia_anchor repo-relative-path < source.cpp\n";
        return 2;
    }
    const std::string source{std::istreambuf_iterator<char>{std::cin}, {}};
    if (std::cin.bad()) return 2;
    const auto result = anatomia::dag::anchor_source(source, argv[1]);
    if (!result) {
        std::cerr << "source rejected (" << reason(result.error()) << ")\n";
        return 1;
    }
    std::cout << result->anchors.id << '\n';
    return std::cout ? 0 : 2;
}
