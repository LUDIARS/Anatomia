#pragma once

#include "../normalize.hpp"
#include <iomanip>
#include <stdexcept>

namespace anatomia::dag::fixture {
// Test fixture only. Quoted fields contain no control characters.
inline AstNode read_node(std::istream& in, unsigned depth = 0) {
    AstNode node;
    unsigned count{};
    if (depth > 100 || !(in >> node.type >> node.named >> node.extra >>
        std::quoted(node.text) >> count) || count > 1024) {
        throw std::runtime_error("invalid projection");
    }
    for (unsigned i = 0; i < count; ++i) node.children.push_back(read_node(in, depth + 1));
    return node;
}

}
