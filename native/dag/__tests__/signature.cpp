#include "../hash.hpp"
#include "../signature.hpp"
#include "projection.hpp"

#include <fstream>
#include <iostream>
#include <sstream>

namespace {
using namespace anatomia::dag;

void verify(std::istream& in) {
    std::string checksum, line;
    if (!std::getline(in, checksum) || checksum != cpp_grammar_sha256) {
        throw std::runtime_error("wrong grammar");
    }
    int count = 0;
    while (std::getline(in, line)) {
        std::istringstream record(line);
        std::string name, policy, parent, signature, body, anchor;
        bool error{};
        if (!(record >> name >> policy >> error >> parent >> std::quoted(signature)
              >> std::quoted(body) >> std::quoted(anchor))) throw std::runtime_error("record");
        AstNode owner;
        if (parent != "-") owner = fixture::read_node(record);
        if (!(record >> std::ws).eof()) throw std::runtime_error("extra fields");
        DefinitionAst input{"cpp", checksum, error, parent, parent == "-" ? nullptr : &owner};
        const auto result = normalize_function(input);
        if (policy == "ok") {
            if (!result || result->signature != signature || result->body != body ||
                make_anchors(result->body, result->signature, "sample.cpp").value().id != anchor) {
                throw std::runtime_error(name);
            }
            input.parent_kind = "";
            if (normalize_function(input) != std::unexpected(NormalizeError::unsupported)) {
                throw std::runtime_error("unknown scope");
            }
            input.parent_kind = parent;
            input.grammar = "unknown";
            if (normalize_function(input) != std::unexpected(NormalizeError::grammar)) {
                throw std::runtime_error("unknown grammar");
            }
        } else if (!((policy == "syntax" && result == std::unexpected(NormalizeError::syntax)) ||
                     (policy == "no_body" && result == std::unexpected(NormalizeError::no_body)) ||
                     (policy == "unsupported" && result == std::unexpected(NormalizeError::unsupported)))) {
            throw std::runtime_error(name);
        }
        std::cout << "PASS " << name << " " << policy << '\n';
        ++count;
    }
    if (count != 28 || in.bad()) throw std::runtime_error("incomplete fixture");
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream fixture(argv[1]);
    try {
        verify(fixture);
    } catch (const std::exception& e) {
        std::cerr << "Signature mismatch: " << e.what() << '\n';
        return 1;
    }
}
