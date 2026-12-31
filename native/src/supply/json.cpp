// @spec 着地点のみ（where）
#include "supply/json.hpp"

#include <utility>

namespace anatomia::supply {
Json encode(const Landing& landing) {
    Json value = {{"domain", landing.domain},
                  {"anchor", landing.anchor ? Json(landing.anchor->value) : Json(nullptr)},
                  {"layer", landing.layer ? Json(*landing.layer) : Json(nullptr)},
                  {"confidence", landing.confidence}};
    if (landing.proposal) value["proposal"] = *landing.proposal;
    return value;
}

Json encode_landings(std::span<const Landing> landings) {
    Json values = Json::array();
    for (const auto& landing : landings) values.push_back(encode(landing));
    return Json{{"landings", std::move(values)}};
}
} // namespace anatomia::supply
