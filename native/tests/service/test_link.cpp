// Domain: delivery-surface
#include "service/link.hpp"
#include "service/services.hpp"
#include "support.hpp"

#include <lapilli/process.hpp>

#include <celeritas/chain_service.hpp>

#include <memory>
#include <string>
#include <utility>

namespace {
using namespace anatomia::service;
using namespace anatomia::service::test;

constexpr std::uint16_t kReadChain = 0x0401;
constexpr std::uint16_t kUnauthenticated = 0x0402;
constexpr std::uint16_t kNotFound = 0x0407;

// Anatomia's entrance with nothing but the chain operations, its Cernere and one caller.
struct Fixture {
    Key own;
    FakeCernere cernere{own.fingerprint};
    const std::string local_name = unique_name("anatomia");
    celeritas::ChainService chains{{}};
    std::unique_ptr<ServiceLink> link;
    Caller praeforma{
        "praeforma", own.fingerprint, {.service = "anatomia", .local_name = local_name, .url = {}}};

    explicit Fixture(std::optional<LinkSettings::Listen> listen = {}) {
        cernere.set_peers({{"praeforma", {.fingerprint = praeforma.key.fingerprint}}});
        auto settings = settings_for(own, cernere);
        settings.listen = std::move(listen);
        auto opened = ServiceLink::open({.settings = std::move(settings),
                                         .operations = chains.operations({}),
                                         .log = {},
                                         .local_name = local_name,
                                         .cernere_local_name = cernere.local_name});
        LAPILLI_CHECK(opened);
        link = std::move(*opened);
        LAPILLI_CHECK(eventually([this] { return link->registered(); }));
    }
    ~Fixture() {
        link.reset();
        chains.stop();
    }
    Fixture(const Fixture&) = delete;
    Fixture& operator=(const Fixture&) = delete;

    [[nodiscard]] std::string credential() const {
        return cernere.credential("praeforma", "anatomia", praeforma.key.fingerprint);
    }
    // The code of the refusal, or 0 for an answer and 1 when the request never got through.
    [[nodiscard]] int read(const std::string& credential, const std::string& subject = {}) const {
        const auto answer = praeforma.call(
            kReadChain, credential,
            Json::object({{"chain", "unknown"}, {"call", "1"}, {"afterSeq", 0}}), subject);
        if (answer.body) return 0;
        return answer.refused ? answer.refused->code : 1;
    }
};
} // namespace

LAPILLI_TEST("a registered service with its credential gets through") {
    Fixture f;
    LAPILLI_CHECK_EQ(f.link->key_sha256(), f.own.fingerprint);
    LAPILLI_CHECK_EQ(f.link->remote_port(), 0);
    LAPILLI_CHECK(!f.link->take_activity());
    LAPILLI_CHECK_EQ(f.read(f.credential()), kNotFound);
    LAPILLI_CHECK(f.link->take_activity());
    LAPILLI_CHECK(!f.link->take_activity());
}

LAPILLI_TEST("a request without a fitting credential is refused, on this machine too") {
    Fixture f;
    const auto& key = f.praeforma.key.fingerprint;
    const auto refused = [&f](const std::string& credential, const std::string& subject = {}) {
        LAPILLI_CHECK_EQ(f.read(credential, subject), kUnauthenticated);
    };
    refused("none");
    refused(f.cernere.credential("praeforma", "memoria", key));
    refused(f.cernere.credential("concordia", "anatomia", key));
    refused(f.cernere.credential("praeforma", "anatomia", f.own.fingerprint));
    refused(f.cernere.credential("praeforma", "anatomia", key, 2));
    refused(f.cernere.credential("praeforma", "anatomia", key, 1, -1000));
    refused(Key().sign("{}"));
    // The way to check a user's proof is not settled, so a request with one never passes.
    refused(f.credential(), "a-user");
    LAPILLI_CHECK(!f.link->take_activity());
    LAPILLI_CHECK_EQ(f.read(f.credential()), kNotFound);
}

LAPILLI_TEST("a change in the register takes effect on open connections") {
    Fixture f;
    LAPILLI_CHECK_EQ(f.read(f.credential()), kNotFound);
    // A new client secret raises the generation. Older credentials end.
    f.cernere.set_peers(
        {{"praeforma", {.fingerprint = f.praeforma.key.fingerprint, .generation = 2}}});
    LAPILLI_CHECK(eventually([&f] { return f.read(f.credential()) == kUnauthenticated; }));
    // The other direction only: it may not call.
    f.cernere.set_peers(
        {{"praeforma", {.fingerprint = f.praeforma.key.fingerprint, .inbound = false}}});
    LAPILLI_CHECK(eventually([&f] { return f.read(f.credential()) == kUnauthenticated; }));
    // A withdrawn key cannot connect at all.
    f.cernere.set_peers({});
    LAPILLI_CHECK(eventually([&f] { return f.read(f.credential()) == 1; }));
    LAPILLI_CHECK(!f.praeforma.peer().route());
}

LAPILLI_TEST("services keep calling while Cernere is away, and the session comes back") {
    Fixture f;
    f.cernere.stop();
    LAPILLI_CHECK(eventually([&f] { return !f.link->registered(); }));
    LAPILLI_CHECK_EQ(f.read(f.credential()), kNotFound);
    f.cernere.start();
    LAPILLI_CHECK(eventually([&f] { return f.link->registered(); }, 20s));
    LAPILLI_CHECK(f.cernere.opened.load() >= 2);
}

LAPILLI_TEST("another machine reaches the same entrance over wss") {
    Fixture f(LinkSettings::Listen{.address = "127.0.0.1", .port = 0});
    const auto port = f.link->remote_port();
    LAPILLI_CHECK(port != 0);
    const Caller remote("praeforma", f.own.fingerprint,
                        {.service = "anatomia",
                         .local_name = {},
                         .url = "wss://127.0.0.1:" + std::to_string(port),
                         .local = false});
    f.cernere.set_peers({{"praeforma", {.fingerprint = remote.key.fingerprint}}});
    const auto params = Json::object({{"chain", "unknown"}, {"call", "1"}, {"afterSeq", 0}});
    const auto credential = f.cernere.credential("praeforma", "anatomia", remote.key.fingerprint);
    LAPILLI_CHECK(eventually([&] {
        const auto answer = remote.call(kReadChain, credential, params);
        return answer.refused && answer.refused->code == kNotFound;
    }));
}

LAPILLI_TEST("an unusable key or a name in use keeps the entrance shut") {
    Fixture f;
    auto broken = settings_for(f.own, f.cernere);
    broken.private_key_pem = "-----BEGIN PRIVATE KEY-----\nfixture\n-----END PRIVATE KEY-----\n";
    const auto unread = Services::open({.settings = broken,
                                        .home_dir = {},
                                        .log = {},
                                        .local_name = {},
                                        .cernere_local_name = {}});
    LAPILLI_CHECK(!unread);
    LAPILLI_CHECK(unread.error().find("fixture") == std::string::npos);
    const auto taken = Services::open({.settings = settings_for(f.own, f.cernere),
                                       .home_dir = {},
                                       .log = {},
                                       .local_name = f.local_name,
                                       .cernere_local_name = f.cernere.local_name});
    LAPILLI_CHECK(!taken);
}

LAPILLI_TEST("the web command refuses a partial setting and starts without any") {
    lapilli::process::Spec spec;
    spec.argv = {"./anatomia", "web", "--home", "isolated-fixture", "--port", "0"};
    spec.env = {{"ANATOMIA_IDLE_SHUTDOWN_MS", "50"}, {"ANATOMIA_VESTIGIUM", "0"}};
    spec.timeout = 20s;
    const auto plain = lapilli::process::run(spec);
    LAPILLI_CHECK_EQ(plain.exit_code, 0);
    LAPILLI_CHECK(plain.err.find("service") == std::string::npos);
    spec.env.emplace_back("ANATOMIA_SERVICE_LINK_KEY", Key().private_pem);
    const auto partial = lapilli::process::run(spec);
    LAPILLI_CHECK_EQ(partial.exit_code, 1);
    LAPILLI_CHECK(partial.err.find("ANATOMIA_SERVICE_LINK_CLIENT_ID is required") !=
                  std::string::npos);
}
