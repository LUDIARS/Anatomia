// Domain: domain-modeling
#include "domains/program/classify.hpp"
#include "domains/program/config.hpp"
#include "domains/program/deps.hpp"
#include "domains/program/derive.hpp"
#include "domains/program/diagnose.hpp"
#include "domains/program/layer_paths.hpp"
#include "domains/program/layer_policy.hpp"
#include "domains/program/types.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <optional>
#include <string>
#include <utility>

namespace anatomia::domains {

static_assert(
    std::same_as<decltype(std::declval<const LayerPolicy&>().allows("", "")), std::optional<bool>>);
static_assert(
    std::same_as<decltype(layer_of_path({}, "")), ProgramDomainResult<std::optional<std::string>>>);
static_assert(noexcept(load_program_domain_config_with_presence("")));

constexpr auto kPolicyPresence =
    "declared empty policy and absent file have separate representations";
LAPILLI_TEST(kPolicyPresence) {
    LoadedProgramDomainConfig absent;
    auto loaded = absent;
    loaded.present = true;
    loaded.config.allow.emplace();
    loaded.config.order.emplace();
    LAPILLI_CHECK(!absent.present);
    LAPILLI_CHECK(!absent.config.allow.has_value());
    LAPILLI_CHECK(!absent.config.order.has_value());
    LAPILLI_CHECK(loaded.present);
    LAPILLI_CHECK(loaded.config.allow->empty());
    LAPILLI_CHECK(loaded.config.order->empty());
    LAPILLI_CHECK_EQ(loaded.config.merge_coupling_threshold, 1.0);
}

constexpr auto kPermissionOrder =
    "dependency policy retains declared order including an explicit empty list";
LAPILLI_TEST(kPermissionOrder) {
    LayerPermissions permissions;
    permissions.set("ui", {"core"});
    permissions.set("core", {});
    const auto copy = permissions;
    LAPILLI_CHECK_EQ(copy.begin()->first, "ui");
    LAPILLI_CHECK(copy.has("core"));
    LAPILLI_CHECK(copy.get("core")->empty());
    LAPILLI_CHECK(!copy.has("other"));
}

} // namespace anatomia::domains
