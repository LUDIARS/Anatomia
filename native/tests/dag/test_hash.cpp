// Domain: static-anatomy
#include "../../src/dag/hash.hpp"

#include <iostream>
#include <iterator>
#include <string>

using anatomia::dag::hash_function;
using anatomia::dag::make_anchors;

namespace {
bool check_contract() {
    if (hash_function("").value() != "e3b0c44298fc1c14" ||
        hash_function("abc").value() != "ba7816bf8f01cfea") return false;
    const auto a = make_anchors("body", "int", "./src\\a.cpp/");
    const auto b = make_anchors("body", "int", "src/a.cpp");
    const auto c = make_anchors("body", "int", "src/b.cpp");
    const auto d = make_anchors("body", "bool", "src/a.cpp");
    return a && b && c && d && a->id == b->id && a->id != c->id &&
           a->structural_hash == c->structural_hash &&
           b->structural_hash != d->structural_hash && b->id != d->id;
}
}

// Test transport only. stdin carries all body bytes, including embedded NUL.
int main(int argc, char** argv) {
    if (argc == 1) return check_contract() ? 0 : 1;
    if (argc != 3) return 2;
    const std::string body(std::istreambuf_iterator<char>{std::cin}, std::istreambuf_iterator<char>{});
    const auto raw = hash_function(body);
    const auto pair = make_anchors(body, argv[1], argv[2]);
    if (!raw || !pair) return 1;
    std::cout << *raw << '\n' << pair->structural_hash << '\n' << pair->id << '\n';
    return std::cout ? 0 : 1;
}
