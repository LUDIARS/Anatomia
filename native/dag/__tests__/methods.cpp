#include "../typescript.hpp"
#include <iostream>
#include <iterator>
#include <string_view>

// Preserve the exact UTF-8 bytes of multiline signatures in a tabular fixture.
static std::string hex_signature(std::string_view text) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    for (unsigned char c : text) {
        result += digits[c >> 4];
        result += digits[c & 15];
    }
    return result;
}

int main(int argc, char** argv) {
    const bool hex = argc == 3 && std::string_view(argv[2]) == "--hex-signature";
    if (argc != 2 && !hex) return 2;
    const std::string input{std::istreambuf_iterator<char>(std::cin), {}};
    auto unit = anatomia::dag::typescript_definitions(input, argv[1]);
    if (!unit) return 1;
    for (const auto& def : *unit) {
        const auto& f = def.anchor;
        std::cout << argv[1] << '\t' << f.start_line << '\t' << f.normalized.name << '\t'
                  << def.start_column << '\t' << (hex ? hex_signature(def.raw_signature) : def.raw_signature) << '\t'
                  << f.normalized.signature << '\t' << f.normalized.body << '\t'
                  << f.anchors.structural_hash << '\t' << f.anchors.id << '\n';
    }
}
