#include "map/project_codes.hpp"

#include "map/detail.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/json.hpp>

#include <algorithm>

namespace anatomia::map {
MapResult<std::string> project_codes_key(const ProjectRoster& roster) noexcept {
    return detail::checked([&] {
        std::string payload = "unavailable";
        if (!roster.error || roster.error->empty()) {
            auto codes = roster.codes;
            std::stable_sort(codes.begin(), codes.end(),
                             [](const ProjectCode& a, const ProjectCode& b) {
                                 return detail::text_value(js::locale_compare(a.id, b.id)) < 0;
                             });
            auto rows = lapilli::Json::array();
            for (const auto& code : codes)
                rows.push_back(lapilli::Json::array({code.id, code.name, code.code}));
            payload = lapilli::json::stringify(rows);
        }
        return lapilli::crypto::sha256_hex(payload).substr(0, 16);
    });
}
} // namespace anatomia::map
