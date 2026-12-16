#include "../hash.hpp"
#include "../normalize.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace anatomia::dag;

// Test fixture only. Quoted fields contain no control characters.
AstNode read_node(std::istream& in, unsigned depth = 0) {
    AstNode node;
    unsigned count{};
    if (depth > 100 || !(in >> node.type >> node.named >> node.extra >>
        std::quoted(node.text) >> count) || count > 1024) {
        throw std::runtime_error("invalid projection");
    }
    for (unsigned i = 0; i < count; ++i) node.children.push_back(read_node(in, depth + 1));
    return node;
}

void verify(std::istream& in) {
    std::string checksum, line;
    if (!std::getline(in, checksum) || checksum != cpp_grammar_sha256) {
        throw std::runtime_error("wrong grammar");
    }
    int count = 0;
    while (std::getline(in, line)) {
        std::istringstream record(line);
        std::string name, policy, expected, signature, anchor;
        bool error{}, present{};
        int row{}, column{};
        if (!(record >> name >> error >> present >> policy >> row >> column >>
              std::quoted(expected) >> std::quoted(signature) >> std::quoted(anchor))) {
            throw std::runtime_error("invalid record");
        }
        AstNode params, body;
        if (present) {
            params = read_node(record);
            body = read_node(record);
        }
        if (!(record >> std::ws).eof()) throw std::runtime_error("extra fields");
        FunctionAst input{"cpp", checksum, error, present ? &params : nullptr,
                          present ? &body : nullptr};
        const auto result = normalize_body(input);
        if (policy == "ok") {
            if (!result || *result != expected ||
                make_anchors(*result, signature, "sample.cpp").value().id != anchor) {
                throw std::runtime_error(name);
            }
        } else {
            const bool matches =
                (policy == "syntax" && result == std::unexpected(NormalizeError::syntax)) ||
                (policy == "no_body" && result == std::unexpected(NormalizeError::no_body)) ||
                (policy == "depth" && result == std::unexpected(NormalizeError::depth)) ||
                (policy == "unsupported" && result == std::unexpected(NormalizeError::unsupported));
            if (!matches) throw std::runtime_error(name);
        }
        input.language = "tsx";
        if (normalize_body(input) != std::unexpected(NormalizeError::grammar)) {
            throw std::runtime_error("language check");
        }
        input.language = "cpp";
        input.grammar = "unrecognized";
        if (normalize_body(input) != std::unexpected(NormalizeError::grammar)) {
            throw std::runtime_error("grammar check");
        }
        std::cout << "PASS " << name << " " << policy << '\n';
        ++count;
    }
    if (count != 46 || in.bad()) throw std::runtime_error("incomplete fixture");
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream fixture(argv[1]);
    try {
        verify(fixture);
    } catch (const std::exception& e) {
        std::cerr << "Normalization mismatch: " << e.what() << '\n';
        return 1;
    }
}
