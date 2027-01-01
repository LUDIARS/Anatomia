// Domain: delivery-surface
// Throwaway keys, a stand-in for Cernere and a calling service. Nothing here leaves the test.
#pragma once

#include "service/settings.hpp"

#include <lapilli/test/check.hpp>

#include <celeritas/node.hpp>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <portus/cbor.hpp>
#include <portus/crypto.hpp>
#include <portus/service_session.hpp>
#include <portus/tls_mutual.hpp>
#include <portus/util.hpp>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace anatomia::service::test {

using namespace std::chrono_literals;
using portus::Json;
using PrivateKey = std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)>;

inline std::int64_t epoch_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

template <class Condition>
bool eventually(Condition&& condition, std::chrono::milliseconds within = 10s) {
    const auto until = std::chrono::steady_clock::now() + within;
    while (!condition()) {
        if (std::chrono::steady_clock::now() > until) return false;
        std::this_thread::sleep_for(5ms);
    }
    return true;
}

inline std::string encoded(const Json& body) { return portus::cbor_encode(body).bytes.value(); }

struct Key {
    PrivateKey key{EVP_PKEY_Q_keygen(nullptr, nullptr, "ED25519"), EVP_PKEY_free};
    std::string private_pem;
    std::string certificate;
    std::string fingerprint;

    Key() {
        const std::unique_ptr<BIO, decltype(&BIO_free_all)> bio(BIO_new(BIO_s_mem()),
                                                                &BIO_free_all);
        PEM_write_bio_PrivateKey(bio.get(), key.get(), nullptr, nullptr, 0, nullptr, nullptr);
        private_pem.resize(static_cast<std::size_t>(BIO_pending(bio.get())));
        BIO_read(bio.get(), private_pem.data(), static_cast<int>(private_pem.size()));
        certificate = portus::tls_self_signed(private_pem);
        fingerprint = portus::tls_key_sha256(certificate).value();
    }
    [[nodiscard]] celeritas::Identity identity() const {
        return {.certificate_pem = certificate, .private_key_pem = private_pem};
    }
    [[nodiscard]] std::string public_bytes() const {
        std::vector<unsigned char> raw(32);
        auto size = raw.size();
        if (EVP_PKEY_get_raw_public_key(key.get(), raw.data(), &size) != 1)
            throw std::runtime_error("no public key");
        return {raw.begin(), raw.end()};
    }
    // PASETO v4.public without a footer. Portus only verifies.
    [[nodiscard]] std::string sign(const std::string& message) const {
        constexpr std::string_view header = "v4.public.";
        const auto length = [](std::uint64_t n) {
            std::string out;
            for (int i = 0; i < 8; ++i, n >>= 8U) out.push_back(static_cast<char>(n & 0xFFU));
            return out;
        };
        std::string text = length(4) + length(header.size());
        text.append(header).append(length(message.size())).append(message);
        text.append(length(0)).append(length(0));
        const std::vector<unsigned char> input(text.begin(), text.end());
        std::vector<unsigned char> signature(64);
        auto size = signature.size();
        const std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> context(EVP_MD_CTX_new(),
                                                                              EVP_MD_CTX_free);
        if (EVP_DigestSignInit(context.get(), nullptr, nullptr, nullptr, key.get()) != 1 ||
            EVP_DigestSign(context.get(), signature.data(), &size, input.data(), input.size()) != 1)
            throw std::runtime_error("no signature");
        return std::string(header) +
               portus::base64url_encode(message + std::string(signature.begin(), signature.end()));
    }
};

// Several tests may run on one machine at once.
inline std::string unique_name(const std::string& service) {
    static const std::string run = std::to_string(std::random_device()());
    static std::atomic<int> next{0};
    return service + "-" + run + "-" + std::to_string(next++);
}

struct RegisteredPeer {
    std::string fingerprint;
    int generation = 1;
    bool inbound = true;
};

// Answers what Cernere's spec/interface/service-link.md describes, for one service.
class FakeCernere {
public:
    static constexpr const char* kCredential = "fixture-id:fixture-secret";
    const Key key;
    const Key signer;
    const std::string local_name = unique_name("cernere");
    std::atomic<int> opened{0};

    explicit FakeCernere(std::string service_fingerprint)
        : service_fingerprint_(std::move(service_fingerprint)) {
        start();
    }
    ~FakeCernere() { stop(); }
    FakeCernere(const FakeCernere&) = delete;
    FakeCernere& operator=(const FakeCernere&) = delete;

    void set_peers(std::map<std::string, RegisteredPeer> peers) {
        std::vector<celeritas::Reply> waiting;
        std::string answer;
        {
            const std::lock_guard lock(mutex_);
            peers_ = std::move(peers);
            ++revision_;
            waiting = std::exchange(waiting_, {});
            answer = encoded(Json::object({{"register", view()}}));
        }
        for (const auto& reply : waiting) reply.finish(answer);
    }
    // A credential for calling `audience` from the connection that shows `fingerprint`.
    [[nodiscard]] std::string credential(const std::string& caller, const std::string& audience,
                                         const std::string& fingerprint, int generation = 1,
                                         std::int64_t lasts_ms = 900'000) const {
        const auto now = epoch_ms();
        return signer.sign(Json::object({{"kind", "service"},
                                         {"sub", caller},
                                         {"aud", audience},
                                         {"cnf", Json::object({{"spki", fingerprint}})},
                                         {"gen", generation},
                                         {"iat", portus::iso_time(now)},
                                         {"exp", portus::iso_time(now + lasts_ms)}})
                               .dump());
    }
    void stop() {
        if (node_) node_->stop();
        node_.reset();
        const std::lock_guard lock(mutex_);
        waiting_.clear();
    }
    void start() {
        celeritas::NodeOptions options;
        options.service = "cernere";
        options.local_name = local_name;
        options.identity = key.identity();
        // It holds requests that wait for changes, and they never get an answer.
        options.stop_drain = 100ms;
        options.peer_check = [this](const celeritas::PeerKey& peer) -> std::optional<std::string> {
            if (peer.sha256 == service_fingerprint_) return "anatomia";
            return std::nullopt;
        };
        options.verify = [](const celeritas::Credentials& c) -> std::optional<celeritas::Caller> {
            if (c.operation == number(portus::ServiceLinkOperation::open_session) &&
                c.service_auth != kCredential)
                return std::nullopt;
            return celeritas::Caller{.service = c.connected_service, .subject = {}};
        };
        const auto add = [&options](portus::ServiceLinkOperation operation, auto handle) {
            celeritas::Operation out;
            out.number = number(operation);
            out.contract_versions = {portus::kServiceLinkVersion};
            out.errors = {.version_unsupported = 0x0501,
                          .unauthenticated = 0x0502,
                          .busy = 0x0506,
                          .unavailable = 0x0507};
            out.handle = std::move(handle);
            options.operations.push_back(std::move(out));
        };
        add(portus::ServiceLinkOperation::open_session,
            [this](const celeritas::Request&, const celeritas::Reply& reply) {
                ++opened;
                const std::lock_guard lock(mutex_);
                reply.finish(encoded(Json::object({{"session", "s"},
                                                   {"token", "own"},
                                                   {"expiresInMs", 900'000},
                                                   {"register", view()}})));
            });
        add(portus::ServiceLinkOperation::wait_register,
            [this](const celeritas::Request& request, const celeritas::Reply& reply) {
                const std::lock_guard lock(mutex_);
                if (request.params.at("revision").as_string() == std::to_string(revision_))
                    waiting_.push_back(reply);
                else
                    reply.finish(encoded(Json::object({{"register", view()}})));
            });
        auto started = celeritas::Node::start(std::move(options));
        if (!started.node)
            throw std::runtime_error("the stand-in did not start: " + started.detail);
        node_ = std::move(started.node);
    }

private:
    static std::uint16_t number(portus::ServiceLinkOperation operation) {
        return static_cast<std::uint16_t>(operation);
    }
    [[nodiscard]] Json view() const {
        Json::Array peers;
        for (const auto& [service, peer] : peers_)
            peers.push_back(Json::object({{"service", service},
                                          {"keys", Json::array({peer.fingerprint})},
                                          {"generation", peer.generation},
                                          {"inbound", peer.inbound},
                                          {"outbound", !peer.inbound},
                                          {"scopes", Json::array()}}));
        return Json::object(
            {{"revision", std::to_string(revision_)},
             {"signingKeys",
              Json::array({Json::object(
                  {{"kid", "v1"}, {"publicKey", portus::base64_encode(signer.public_bytes())}})})},
             {"peers", std::move(peers)}});
    }

    const std::string service_fingerprint_;
    mutable std::mutex mutex_;
    std::map<std::string, RegisteredPeer> peers_;
    int revision_ = 1;
    std::vector<celeritas::Reply> waiting_;
    std::unique_ptr<celeritas::Node> node_;
};

// A service that calls Anatomia.
class Caller {
public:
    const Key key;

    Caller(const std::string& service, const std::string& anatomia_fingerprint,
           celeritas::PeerAddress anatomia)
        : address_(std::move(anatomia)) {
        celeritas::NodeOptions options;
        options.service = service;
        options.identity = key.identity();
        options.local = false;
        options.peer_check =
            [anatomia_fingerprint](const celeritas::PeerKey& peer) -> std::optional<std::string> {
            if (peer.sha256 == anatomia_fingerprint) return "anatomia";
            return std::nullopt;
        };
        auto started = celeritas::Node::start(std::move(options));
        if (!started.node) throw std::runtime_error("the caller did not start: " + started.detail);
        node = std::move(started.node);
    }
    ~Caller() { node->stop(); }
    Caller(const Caller&) = delete;
    Caller& operator=(const Caller&) = delete;

    [[nodiscard]] celeritas::Peer peer() const { return node->peer(address_); }
    [[nodiscard]] celeritas::Answer call(std::uint16_t operation, const std::string& credential,
                                         const Json& params,
                                         const std::string& subject = {}) const {
        celeritas::Outgoing request;
        request.operation = operation;
        request.contract_version = 1;
        request.service_auth = credential;
        request.subject_auth = subject;
        request.params = encoded(params);
        return peer().call(std::move(request), 5s);
    }

    std::unique_ptr<celeritas::Node> node;

private:
    const celeritas::PeerAddress address_;
};

inline LinkSettings settings_for(const Key& own, const FakeCernere& cernere) {
    return {.private_key_pem = own.private_pem,
            .client_id = "fixture-id",
            .client_secret = "fixture-secret",
            .cernere_keys = {cernere.key.fingerprint},
            .cernere_url = {},
            .listen = {}};
}

} // namespace anatomia::service::test
