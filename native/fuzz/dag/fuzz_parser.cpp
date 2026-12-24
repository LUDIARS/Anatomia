// Domain: static-anatomy
#include "dag/parser.hpp"

#include <lapilli/text.hpp>

#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <span>
#include <string>

namespace {

// Use the same UTF-8 replacement semantics as Node when it reads a source file.
void check_source(std::span<const std::uint8_t> input) {
    std::string bytes;
    bytes.reserve(input.size());
    for (const auto byte : input) bytes.push_back(std::bit_cast<char>(byte));
    const auto source = lapilli::text::to_utf16(bytes);
    for (const auto lang : {anatomia::Lang::Cpp, anatomia::Lang::CSharp, anatomia::Lang::TypeScript,
                            anatomia::Lang::Tsx}) {
        const auto tree = anatomia::dag::parse(source, lang);
        if (!tree) std::abort();
        const auto& root = tree->root_node();
        const auto* info = tree->node_info(root);
        if (!info || root.parent || root.start_index > info->end_index ||
            info->end_index > source.size()) {
            std::abort();
        }
    }
}

} // namespace

// A recoverable syntax error must still yield a usable tree in all four grammars.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) noexcept {
    try {
        check_source({data, size});
        return 0;
    } catch (...) {
        std::abort();
    }
}
