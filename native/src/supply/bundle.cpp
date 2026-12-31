// @spec feature: context 供給（ContextBundle / landing / impact）
#include "supply/bundle.hpp"

#include "dag/hash.hpp"
#include "supply/gates/findings.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <string_view>
#include <utility>

namespace anatomia::supply {
namespace {
// Sort by key in UTF-16 order and keep the first item of each key.
template <class T, class Key>
std::vector<T> unique_sorted(std::vector<T> items, Key key) {
    std::ranges::stable_sort(items, lapilli::text::JsLess{}, key);
    const auto rest = std::ranges::unique(items, {}, key);
    items.erase(rest.begin(), rest.end());
    return items;
}

template <class T, class Line>
std::string section(std::string_view title, std::span<const T> items, std::string_view fallback,
                    std::string_view separator, Line line) {
    std::vector<std::string> lines;
    lines.reserve(items.size());
    for (const auto& item : items) lines.push_back(line(item));
    const auto body = detail::join(lines, separator);
    return std::string{title}.append(body.empty() ? fallback : std::string_view{body});
}

std::string_view severity_name(RuleSeverity severity) {
    return severity == RuleSeverity::Block ? "block" : "warn";
}

std::string entry_line(const NearestEntry& entry) {
    return "  - [" + detail::join(entry.classes, "/") + "] " + entry.name + " (" + entry.path +
           ") +" + std::to_string(entry.distance);
}
} // namespace

SupplyResult<std::string> bundle_content_key(std::span<const AnchorId> landing_anchors) {
    std::vector<std::string> ids;
    const std::vector<AnchorId> anchors{landing_anchors.begin(), landing_anchors.end()};
    for (const auto& anchor : detail::unique_anchors(anchors)) ids.push_back(anchor.value);
    auto digest = dag::sha256_hex(detail::join(ids, "\n"));
    if (!digest) return Unexpected{SupplyFailure{SupplyError::Digest, "bundle content key"}};
    return std::move(*digest);
}

SupplyResult<AddressedBundle> assemble_bundle(const BundleInputs& inputs) {
    auto key = bundle_content_key(inputs.landing_anchors);
    if (!key) return Unexpected{key.error()};
    ContextBundle bundle;
    const auto landings = detail::unique_anchors(inputs.landing_anchors);
    if (!landings.empty()) bundle.landing_anchor = landings.front();
    bundle.applicable_rules =
        unique_sorted(inputs.rules, [](const Rule& rule) -> const std::string& { return rule.id; });
    bundle.spec_clauses =
        unique_sorted(inputs.spec_clauses,
                      [](const SpecClause& clause) -> const std::string& { return clause.id; });
    auto exemplars = inputs.exemplars;
    std::erase_if(exemplars, [](const FunctionNode& function) { return !function.id; });
    bundle.exemplars =
        unique_sorted(std::move(exemplars), [](const FunctionNode& function) -> std::string_view {
            return function.id ? std::string_view{function.id->value} : std::string_view{};
        });
    bundle.impact_radius = detail::unique_anchors(inputs.impact_radius);
    bundle.existing_domains =
        unique_sorted(inputs.existing_domains,
                      [](const std::string& domain) -> const std::string& { return domain; });
    // The entry layer has already ranked these by distance.
    if (inputs.nearest_entries) bundle.nearest_entries = *inputs.nearest_entries;
    return AddressedBundle{std::move(bundle), std::move(*key)};
}

std::vector<BundleSegment> order_bundle_segments(const ContextBundle& bundle) {
    using Kind = BundleSegment::Kind;
    std::vector<BundleSegment> result;
    result.push_back(
        {Kind::Domains, true,
         section<std::string>("Existing domains (do not reinvent): ", bundle.existing_domains,
                              "(none)", ", ", [](const std::string& domain) { return domain; })});
    result.push_back({Kind::Rules, true,
                      section<Rule>("Applicable rules:\n", bundle.applicable_rules, "  (none)",
                                    "\n", [](const Rule& rule) {
                                        return "  - [" + std::string{severity_name(rule.severity)} +
                                               "] " + rule.id + ": " + rule.description;
                                    })});
    result.push_back({Kind::Spec, true,
                      section<SpecClause>("Spec clauses:\n", bundle.spec_clauses, "  (none)", "\n",
                                          [](const SpecClause& clause) {
                                              return "  - " + clause.id + " (" + clause.heading +
                                                     ")";
                                          })});
    result.push_back({Kind::Exemplars, true,
                      section<FunctionNode>("Sibling exemplars:\n", bundle.exemplars, "  (none)",
                                            "\n", [](const FunctionNode& function) {
                                                return "  - " + function.name + " [anchor=" +
                                                       (function.id ? function.id->value : "null") +
                                                       "]";
                                            })});
    result.push_back({Kind::Impact, false,
                      section<AnchorId>("Impact radius: ", bundle.impact_radius, "(none)", ", ",
                                        [](const AnchorId& id) { return id.value; })});
    result.push_back(
        {Kind::Entries, false,
         section<NearestEntry>("Reached from entry points:\n", bundle.nearest_entries,
                               "  (none — unrooted or not derived)", "\n", entry_line)});
    result.push_back({Kind::Landing, false,
                      "Landing anchor: " + (bundle.landing_anchor ? bundle.landing_anchor->value
                                                                  : "(novel — propose)")});
    return result;
}
} // namespace anatomia::supply
