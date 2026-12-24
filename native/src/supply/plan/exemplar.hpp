// Domain: supply-verify
#pragma once

#include "supply/error.hpp"
#include "supply/landing.hpp"
#include "supply/plan/collect.hpp"

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace anatomia::supply {

// Optional task text for choosing a relevant precedent.
struct ExemplarOptions {
    std::optional<std::string> task;
};
using SiblingPathOf = std::function<std::optional<std::string>(const Sibling&)>;

// Locate an example implementation in the selected domain.
[[nodiscard]] SupplyResult<std::optional<PlanExemplar>> find_exemplar(
    const PlanRepo& repo, std::string_view domain,
    const ExemplarOptions& options = ExemplarOptions{});
// Choose a representative API using layer, task and optional path evidence.
[[nodiscard]] std::optional<Sibling> pick_exemplar_sibling(
    std::span<const Sibling> siblings, std::optional<std::string_view> domain_layer,
    std::string_view task, const SiblingPathOf& path_of = SiblingPathOf{});
// Look up the layer associated with a domain when known.
[[nodiscard]] std::optional<std::string> domain_layer(const PlanRepo& repo,
                                                      std::string_view domain);

} // namespace anatomia::supply
