#include "../source.hpp"

#include <charconv>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace anatomia::dag;

std::string decode(std::string_view hex) {
    if (hex == "-") return {};
    if (hex.size() % 2 != 0) throw std::runtime_error("odd hex length");
    std::string bytes;
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        unsigned value{};
        const auto start = hex.data() + i;
        const auto parsed = std::from_chars(start, start + 2, value, 16);
        if (parsed.ec != std::errc{} || parsed.ptr != start + 2) throw std::runtime_error("hex");
        bytes.push_back(static_cast<char>(value));
    }
    return bytes;
}

bool rejected_as(SourceError error, std::string_view label) {
    return (error == SourceError::syntax && label == "syntax") ||
           (error == SourceError::no_body && label == "no_body") ||
           (error == SourceError::depth && label == "depth") ||
           (error == SourceError::unsupported && label == "unsupported");
}

void verify(const std::string& dir, const std::string& suite) {
    const auto path = dir + "/" + suite;
    std::ifstream inputs(path + ".sources"), oracle(path + ".golden");
    std::string line;
    if (!std::getline(oracle, line) || line != cpp_grammar_sha256) {
        throw std::runtime_error("unexpected Node fixture");
    }
    int count = 0;
    int matched = 0;
    while (std::getline(oracle, line)) {
        std::istringstream row(line);
        std::string key, name, hex, policy, signature, body, id, ignored;
        if (!(inputs >> key >> hex) || !(row >> name) || key != name) {
            throw std::runtime_error("source/fixture order");
        }
        // Do not deserialize or pass the stored AST into the native path.
        const auto result = anchor_source(decode(hex), "sample.cpp");
        if (suite == "signature") {
            row >> policy >> ignored >> ignored >> std::quoted(signature) >> std::quoted(body);
        } else {
            row >> ignored >> ignored >> policy >> ignored >> ignored >> std::quoted(body)
                >> std::quoted(signature);
        }
        if (!(row >> std::quoted(id))) throw std::runtime_error("oracle prefix");
        if (policy == "ok") {
            if (!result || result->normalized.body != body ||
                result->normalized.signature != signature || result->anchors.id != id) {
                throw std::runtime_error(name);
            }
            ++matched;
        } else if (result || !rejected_as(result.error(), policy)) {
            throw std::runtime_error(name);
        }
        std::cout << "PASS source " << suite << " " << name << " " << policy << '\n';
        ++count;
    }
    const bool sig = suite == "signature";
    if (count != (sig ? 54 : 46) || matched != (sig ? 38 : 34) ||
        oracle.bad() || inputs.bad() || !(inputs >> std::ws).eof()) {
        throw std::runtime_error("incomplete sources");
    }
    std::cout << matched << " exact, " << count - matched << " rejected\n";
}

void boundaries() {
    const auto multi = anchor_source("int a(){} int b(){}", "sample.cpp");
    const auto bad = anchor_source("int f(){}\xff", "sample.cpp");
    const auto nul = anchor_source(std::string_view{"int f(){}\0", 10}, "sample.cpp");
    if (multi || multi.error() != SourceError::multiple ||
        bad || bad.error() != SourceError::encoding || nul || nul.error() != SourceError::encoding) {
        throw std::runtime_error("invalid input accepted");
    }
}
}

int main(int argc, char** argv) {
    if (argc != 3) return 2;
    try {
        verify(argv[1], argv[2]);
        boundaries();
    } catch (const std::exception& e) {
        std::cerr << "Source mismatch: " << e.what() << '\n';
        return 1;
    }
}
