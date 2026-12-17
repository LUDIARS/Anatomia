#include "../target.hpp"
#include "hex.hpp"

#include <fstream>
#include <iomanip>
#include <iostream>

namespace {
using namespace anatomia::dag;

void compare_matches(std::istream& in, const TranslationUnit& unit, std::string_view query, Lookup mode) {
    const auto matches = lookup(unit, query, mode);
    std::size_t count{};
    if (!(in >> count) || !matches || matches->size() != count) throw std::runtime_error("hit count");
    for (const auto index : *matches) {
        std::string id;
        if (!(in >> id) || unit.at(index).anchors.id != id) throw std::runtime_error("hit order");
    }
}

void verify_scope() {
    constexpr auto patch="diff --git a/a.cpp b/a.cpp\n--- a/a.cpp\n+++ b/a.cpp\n@@ -1 +1 @@\n-old\n+new\n";
    std::vector<ScopedSource> scope{{"sub/a.cpp","old\n"}};
    if (resolve_replacement(scope,patch)!=std::unexpected(TargetError::unknown))
        throw std::runtime_error("basename fallback");
    scope.push_back({"a.cpp","old\n"});
    auto exact=resolve_replacement(scope,patch);
    if (!exact || exact->index!=1 || exact->postimage!="new") throw std::runtime_error("target");
    scope.push_back({"a.cpp","different\n"});
    if (resolve_replacement(scope,patch)!=std::unexpected(TargetError::ambiguous))
        throw std::runtime_error("ambiguous scope");
}

void verify(std::istream& in) {
    std::string key, policy, hex;
    unsigned definitions{}, queries{};
    unsigned cases = 0;
    while (in >> key) {
        if (!(in >> policy >> hex >> definitions >> queries)) throw std::runtime_error("case header");
        const auto unit = anchor_unit(fixture::decode(hex), "sample.cpp");
        if (policy == "ok") {
            if (!unit || unit->size() != definitions) throw std::runtime_error(key + " count");
        } else if (unit || !((policy == "syntax" && unit.error() == SourceError::syntax) ||
                             (policy == "unsupported" && unit.error() == SourceError::unsupported))) {
            throw std::runtime_error(key + " rejection");
        }
        for (unsigned i = 0; i < definitions; ++i) {
            std::string name, full, signature, body, id;
            unsigned row{};
            if (!(in >> std::quoted(name) >> std::quoted(full) >> row >> std::quoted(signature)
                     >> std::quoted(body) >> id)) throw std::runtime_error("oracle row");
            // Retain Node's recovered rows for review, never expose partial IDs.
            if (!unit) continue;
            const auto& fn = unit->at(i);
            if (fn.normalized.name != name || fn.normalized.qualified_name != full ||
                fn.start_line != row || fn.normalized.signature != signature ||
                fn.normalized.body != body || fn.anchors.id != id) {
                throw std::runtime_error(key + " " + full);
            }
        }
        for (unsigned i = 0; i < queries; ++i) {
            std::string query;
            if (!unit || !(in >> std::quoted(query))) throw std::runtime_error("query");
            compare_matches(in, *unit, query, Lookup::find);
            compare_matches(in, *unit, query, Lookup::qualified);
        }
        ++cases;
        std::cout << "PASS " << key << " " << policy << " rows=" << definitions
                  << " queries=" << queries << '\n';
    }
    if (!in.eof() || cases != 11) throw std::runtime_error("incomplete unit fixture");
}
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    std::ifstream input(argv[1]);
    try {
        verify_scope();
        verify(input);
    } catch (const std::exception& e) {
        std::cerr << "Unit mismatch: " << e.what() << '\n';
        return 1;
    }
}
