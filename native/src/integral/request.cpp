#include "integral/request.hpp"

#include "integral/query_json.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>

namespace anatomia::integral {
namespace {
using Climb = IntegralRange::Climb;

// The property, or null when `value?.[key] ?? default` takes the default.
const Json* property(const Json& value, const char* key) {
    if (!value.is_object()) return nullptr;
    const auto found = value.find(key);
    return found == value.end() || found->is_null() ? nullptr : &*found;
}

double to_number(const Json& value) {
    if (value.is_number()) return lapilli::json::js_number_value(value);
    if (value.is_boolean()) return value.get<bool>() ? 1 : 0;
    return lapilli::js_math::js_to_number(detail::to_js_string(value));
}

std::optional<double> limit(const Json& range, const char* key) {
    const auto* value = property(range, key);
    if (!value) return std::nullopt;
    return to_number(*value);
}

// The elements of `[...value]`. An array item that is not text never names an anchor or domain.
Expected<std::optional<std::vector<std::string>>, IntegralError> texts(const Json& hint,
                                                                       const char* key) {
    const auto* value = property(hint, key);
    if (!value) return std::optional<std::vector<std::string>>{};
    std::vector<std::string> out;
    if (value->is_array()) {
        for (const auto& item : *value)
            if (item.is_string()) out.push_back(item.get<std::string>());
    } else if (value->is_string()) {
        // Spreading a string yields its code points.
        const auto units = lapilli::text::to_utf16(value->get_ref<const std::string&>());
        for (std::size_t i = 0; i < units.size(); ++i) {
            const bool pair =
                units.at(i) >= 0xd800 && units.at(i) <= 0xdbff && i + 1 < units.size();
            out.push_back(lapilli::text::to_utf8(units.substr(i, pair ? 2 : 1)));
            if (pair) ++i;
        }
    } else {
        return Unexpected{IntegralError::Decode};
    }
    return std::optional{std::move(out)};
}
} // namespace

std::optional<IntegralScope> scope_from(std::string_view name) {
    if (name == "function") return IntegralScope::Function;
    if (name == "domain") return IntegralScope::Domain;
    if (name == "scene") return IntegralScope::Scene;
    return std::nullopt;
}

Expected<IntegralGraphHint, IntegralError> read_hint(const Json& value) {
    IntegralGraphHint hint;
    hint.source = value;
    auto seeds = texts(value, "seedAnchors");
    if (!seeds) return Unexpected{seeds.error()};
    if (*seeds) {
        hint.seed_anchors.emplace();
        for (auto& seed : **seeds) hint.seed_anchors->push_back({std::move(seed)});
    }
    if (const auto* given = property(value, "seedAnchors"); given && given->is_array()) {
        for (const auto& seed : *given) {
            const bool repeated =
                !seed.is_structured() && std::ranges::contains(hint.other_seeds, seed);
            if (!seed.is_string() && !repeated) hint.other_seeds.push_back(seed);
        }
    }
    auto domains = texts(value, "knownDomains");
    if (!domains) return Unexpected{domains.error()};
    hint.known_domains = std::move(*domains);
    auto scenes = texts(value, "knownScenes");
    if (!scenes) return Unexpected{scenes.error()};
    hint.known_scenes = std::move(*scenes);
    return hint;
}

IntegralRange read_range(const Json& value) {
    IntegralRange range;
    range.source = value;
    range.max_hops = limit(value, "maxHops");
    range.max_nodes = limit(value, "maxNodes");
    range.budget_ms = limit(value, "budgetMs");
    if (const auto* climb = property(value, "climb")) {
        constexpr std::array<std::string_view, 5> kLevels{"function", "module", "domain", "scene",
                                                          "scene-adjacent"};
        const auto found = std::ranges::find(kLevels, detail::to_js_string(*climb));
        // Comparisons with an undefined level are all false.
        range.climb =
            found == kLevels.end() ? Climb::Function : static_cast<Climb>(found - kLevels.begin());
    }
    return range;
}

} // namespace anatomia::integral
