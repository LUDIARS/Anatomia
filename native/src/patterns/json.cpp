#include "patterns/json.hpp"

#include <array>

namespace anatomia::patterns {

std::string_view kind_name(AccessPatternKind kind) {
    constexpr std::array<std::string_view, 4> kNames{"singleton", "service-locator", "facade",
                                                     "network"};
    return kNames.at(static_cast<std::size_t>(kind));
}

Json patterns_json(std::span<const AccessPattern> patterns) {
    auto out = Json::array();
    for (const auto& pattern : patterns) {
        Json row = {{"name", pattern.name},
                    {"file", pattern.file},
                    {"line", pattern.line},
                    {"kind", kind_name(pattern.kind)},
                    {"reason", pattern.reason}};
        if (pattern.target) row["target"] = *pattern.target;
        row["accessors"] = Json::array();
        for (const auto& accessor : pattern.accessors)
            row["accessors"].push_back({{"domain", accessor.domain}, {"access", accessor.access}});
        out.push_back(std::move(row));
    }
    return out;
}

} // namespace anatomia::patterns
