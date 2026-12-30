// Domain: delivery-surface
#include "service/settings.hpp"

#include <lapilli/test/check.hpp>

#include <cstdlib>
#include <map>
#include <string>
#include <string_view>

namespace {
namespace service = anatomia::service;
using Variables = std::map<std::string, std::string, std::less<>>;

const std::string kFingerprint(64, 'a');
constexpr const char* kFoldedKey =
    "-----BEGIN PRIVATE KEY-----\\nfixture\\n-----END PRIVATE KEY-----";

Variables complete() {
    return {{"ANATOMIA_SERVICE_LINK_KEY", kFoldedKey},
            {"ANATOMIA_SERVICE_LINK_CLIENT_ID", "fixture-id"},
            {"ANATOMIA_SERVICE_LINK_CLIENT_SECRET", "fixture-secret"},
            {"ANATOMIA_SERVICE_LINK_CERNERE_KEYS", kFingerprint}};
}

auto read(const Variables& variables) {
    return service::read_link_settings(
        [&variables](std::string_view name) -> std::optional<std::string> {
            const auto found = variables.find(name);
            return found == variables.end() ? std::nullopt : std::optional(found->second);
        });
}

std::string problem(Variables variables, const std::string& name, const std::string& value) {
    variables[name] = value;
    const auto result = read(variables);
    return result ? "accepted" : result.error();
}
} // namespace

LAPILLI_TEST("without settings the entrance stays shut") {
    const auto none = read({{"ANATOMIA_WEB_TOKEN", "unrelated"}});
    LAPILLI_CHECK(none && !none->has_value());
    const auto blank = read({{"ANATOMIA_SERVICE_LINK_KEY", "  "}});
    LAPILLI_CHECK(blank && !blank->has_value());
}

LAPILLI_TEST("a complete set is read, with the folded key restored") {
    auto variables = complete();
    variables["ANATOMIA_SERVICE_LINK_CERNERE_KEYS"] = kFingerprint + " , " + std::string(64, 'b');
    variables["ANATOMIA_SERVICE_LINK_CERNERE_URL"] = "wss://cernere.example:7443";
    variables["ANATOMIA_SERVICE_LINK_LISTEN"] = "[::1]:7444";
    const auto result = read(variables);
    LAPILLI_CHECK(result && result->has_value());
    const auto& settings = **result;
    LAPILLI_CHECK_EQ(settings.private_key_pem,
                     "-----BEGIN PRIVATE KEY-----\nfixture\n-----END PRIVATE KEY-----\n");
    LAPILLI_CHECK_EQ(settings.cernere_keys.size(), 2U);
    LAPILLI_CHECK_EQ(settings.cernere_keys.back(), std::string(64, 'b'));
    LAPILLI_CHECK_EQ(settings.cernere_url, "wss://cernere.example:7443");
    LAPILLI_CHECK_EQ(settings.listen->address, "::1");
    LAPILLI_CHECK_EQ(settings.listen->port, 7444);
}

LAPILLI_TEST("a partial set names what is missing") {
    for (const auto& [name, value] : complete()) {
        auto variables = complete();
        variables.erase(name);
        const auto result = read(variables);
        LAPILLI_CHECK(!result);
        LAPILLI_CHECK(result.error().starts_with(name + " is required"));
    }
    LAPILLI_CHECK(!read({{"ANATOMIA_SERVICE_LINK_LISTEN", "127.0.0.1:7444"}}));
}

LAPILLI_TEST("an unreadable value is refused without repeating it") {
    const auto check = [](const std::string& name, const std::string& value) {
        const auto text = problem(complete(), name, value);
        LAPILLI_CHECK(text.starts_with(name + " must be"));
        LAPILLI_CHECK(text.find(value) == std::string::npos);
    };
    check("ANATOMIA_SERVICE_LINK_KEY", "not-a-key");
    check("ANATOMIA_SERVICE_LINK_CLIENT_ID", "id:other");
    check("ANATOMIA_SERVICE_LINK_CERNERE_KEYS", std::string(64, 'A'));
    check("ANATOMIA_SERVICE_LINK_CERNERE_KEYS",
          kFingerprint + "," + kFingerprint + "," + kFingerprint);
    check("ANATOMIA_SERVICE_LINK_CERNERE_URL", "https://cernere.example");
    for (const auto* listen :
         {"7444", "127.0.0.1:", "127.0.0.1:0", "127.0.0.1:70000", ":7444", "127.0.0.1:74x"})
        check("ANATOMIA_SERVICE_LINK_LISTEN", listen);
}

LAPILLI_TEST("the secrets leave the environment once they are read") {
#ifndef _WIN32
    for (const auto& [name, value] : complete()) ::setenv(name.c_str(), value.c_str(), 1);
    const auto result = service::take_link_settings();
    LAPILLI_CHECK(result && result->has_value());
    LAPILLI_CHECK(std::getenv("ANATOMIA_SERVICE_LINK_KEY") == nullptr);
    LAPILLI_CHECK(std::getenv("ANATOMIA_SERVICE_LINK_CLIENT_SECRET") == nullptr);
    LAPILLI_CHECK(std::getenv("ANATOMIA_SERVICE_LINK_CLIENT_ID") != nullptr);
#endif
}
