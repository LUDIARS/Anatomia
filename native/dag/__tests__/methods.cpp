#include "../typescript.hpp"
#include <iostream>
#include <iterator>

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string input{std::istreambuf_iterator<char>(std::cin), {}};
    auto unit = anatomia::dag::typescript_definitions(input, argv[1]);
    if (!unit) return 1;
    for (const auto& def : *unit) {
        const auto& f = def.anchor;
        std::cout << argv[1] << '\t' << f.start_line << '\t' << f.normalized.name << '\t'
                  << def.start_column << '\t' << def.raw_signature << '\t'
                  << f.normalized.signature << '\t' << f.normalized.body << '\t'
                  << f.anchors.structural_hash << '\t' << f.anchors.id << '\n';
    }
}
