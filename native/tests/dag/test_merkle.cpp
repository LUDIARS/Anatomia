// Domain: static-anatomy
#include "../../src/dag/merkle.hpp"

#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace {
using namespace anatomia::dag;
using Children = std::vector<std::optional<std::string>>;
using namespace std::string_view_literals;

void verify(std::istream& golden) {
    auto check = [&](std::string_view name, std::string_view actual) {
        std::string line;
        if (!std::getline(golden, line) || line != std::string{name} + " " + std::string{actual}) {
            throw std::runtime_error(std::string{name});
        }
        std::cout << "PASS " << name << '\n';
    };
    const auto anchor = [](std::string_view body, std::string_view path) {
        return make_anchors(body, "(sig)", path).value().id;
    };
    const auto a = anchor("λ\0x"sv, "./src\\a.cpp/");
    const auto b = anchor("body", "b.cpp");
    const auto c = anchor("λ\0y"sv, "src/a.cpp");
    check("anchor", a);
    check("normalized", anchor("λ\0x"sv, "src/a.cpp"));
    check("other", b);
    check("edited", c);
    check("emptyFile", file_hash({}).value());
    check("emptyRepo", repo_hash({}).value());
    const auto second = file_hash(Children{b}).value();
    check("single", second);
    const Children ids{b, a};
    const auto first = file_hash(ids).value();
    check("file", first);
    check("reversedFile", file_hash(Children{a, b}).value());
    check("duplicate", file_hash(Children{b, b}).value());
    check("short", file_hash(Children{"2222", "1111"}).value());
    check("extremes", file_hash(Children{std::string(16, 'f'), std::string(16, '0')}).value());
    check("many", file_hash(Children(4097, a)).value());
    const auto changed = file_hash(Children{b, c}).value();
    check("changed", changed);
    const Children files{first, second};
    check("repo", repo_hash(files).value());
    check("reversedRepo", repo_hash(Children{second, first}).value());
    check("repeatedRepo", repo_hash(Children{first, first}).value());
    check("changedRepo", repo_hash(Children{changed, second}).value());
    if (file_hash(Children{a, std::nullopt}).error() != HashError::missing_anchor ||
        repo_hash(Children{std::nullopt, first}).error() != HashError::missing_file_hash) {
        throw std::runtime_error("missing child contract");
    }
    check("missingAnchor", "missing");
    check("missingFile", "missing");
    if (golden.peek() != std::istream::traits_type::eof() || golden.bad() ||
        ids != Children{b, a} || files != Children{first, second} || changed == first) {
        throw std::runtime_error("fixture or input invariant");
    }
    for (const auto invalid : {"", "AB", "0\n1", "g"}) {
        if (file_hash(Children{invalid}).error() != HashError::invalid_hex ||
            repo_hash(Children{invalid}).error() != HashError::invalid_hex) {
            throw std::runtime_error("invalid child contract");
        }
    }
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream golden(argv[1]);
    try {
        verify(golden);
    } catch (const std::exception& error) {
        std::cerr << "Merkle mismatch: " << error.what() << '\n';
        return 1;
    }
}
