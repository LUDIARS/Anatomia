// Domain: delivery-surface
// @spec code.graph.select / code.symbol.search
#pragma once

#include "common/types.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::service {

[[nodiscard]] std::string_view kind_name(NodeKind kind);
[[nodiscard]] std::string lower(std::string_view text);

// Finds words in the names and paths of symbols without regard to case.
class Terms {
public:
    explicit Terms(const std::vector<std::string>& terms);
    // The positions of the terms that the symbol contains.
    [[nodiscard]] std::vector<std::size_t> in(std::string_view name, std::string_view path) const;

private:
    std::vector<std::string> terms_;
};

} // namespace anatomia::service
