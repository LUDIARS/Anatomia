// Domain: delivery-surface
// @spec つなぎ方 / 認証と認可
#include "service/link.hpp"

#include <celeritas/node.hpp>
#include <portus/cbor.hpp>
#include <portus/service_session.hpp>
#include <portus/service_trust.hpp>
#include <portus/tls_mutual.hpp>

#include <atomic>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace anatomia::service {
namespace {
constexpr const char* kCernere = "cernere";
// Waiting for changes in the register may take Cernere 10 seconds.
constexpr std::chrono::milliseconds kCernereAnswers{15000};

struct Identity {
    std::string certificate_pem;
    std::string key_sha256;
};

std::optional<Identity> make_identity(const std::string& private_key_pem) {
    try {
        Identity out{.certificate_pem = portus::tls_self_signed(private_key_pem), .key_sha256 = {}};
        auto fingerprint = portus::tls_key_sha256(out.certificate_pem);
        if (!fingerprint) return std::nullopt;
        out.key_sha256 = *std::move(fingerprint);
        return out;
    } catch (const std::exception&) {
        // The text could quote the key.
        return std::nullopt;
    }
}

std::string describe(const celeritas::Answer& answer) {
    if (answer.refused) return "refused with code " + std::to_string(answer.refused->code);
    return answer.reason;
}
} // namespace

struct ServiceLink::Impl {
    const std::string key_sha256;
    const std::function<void(const std::string&)> log;
    const celeritas::PeerAddress cernere;
    std::atomic<bool> active{false};
    portus::ServiceTrust trust;
    // The session calls through the node, so the node outlives it but stops first.
    std::unique_ptr<celeritas::Node> node;
    std::unique_ptr<portus::ServiceSession> session;

    Impl(const LinkOptions& options, std::string fingerprint)
        : key_sha256(std::move(fingerprint)),
          log(options.log),
          cernere{.service = kCernere,
                  .local_name = options.cernere_local_name,
                  .url = options.settings.cernere_url},
          trust(kServiceName, {.service = kCernere, .keys = options.settings.cernere_keys}) {}
    ~Impl() {
        if (node) node->stop();
        if (session) session->stop();
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    void write(const std::string& line) const {
        if (log) log(line);
    }

    std::optional<celeritas::Caller> verify(const celeritas::Credentials& credentials) {
        // Nothing here can tell whether a user's proof was withdrawn, so none is accepted. Treating
        // the request as one without a user would hide whose request it is.
        if (!credentials.subject_auth.empty()) return std::nullopt;
        if (!trust.accepts({credentials.service_auth, credentials.connected_service,
                            credentials.connected_key}))
            return std::nullopt;
        active.store(true, std::memory_order_relaxed);
        return celeritas::Caller{.service = credentials.connected_service, .subject = {}};
    }

    portus::ServiceLinkAnswer ask_cernere(portus::ServiceLinkOperation operation,
                                          const std::string& service_auth,
                                          const portus::Json& params,
                                          std::chrono::milliseconds wait) const {
        auto body = portus::cbor_encode(params);
        if (!body.bytes) return {.body = std::nullopt, .reason = "the request cannot be encoded"};
        celeritas::Outgoing request;
        request.operation = static_cast<std::uint16_t>(operation);
        request.contract_version = portus::kServiceLinkVersion;
        request.service_auth = service_auth;
        request.params = *std::move(body.bytes);
        auto answer = node->peer(cernere).call(std::move(request), wait);
        if (!answer.body) return {.body = std::nullopt, .reason = describe(answer)};
        return {.body = std::move(answer.body), .reason = {}};
    }

    std::optional<std::string> start(LinkOptions options, std::string certificate) {
        celeritas::NodeOptions out;
        out.service = kServiceName;
        out.local_name = std::move(options.local_name);
        out.identity = {.certificate_pem = std::move(certificate),
                        .private_key_pem = std::move(options.settings.private_key_pem)};
        out.peer_check = [this](const celeritas::PeerKey& key) {
            return trust.service_for_key(key.sha256);
        };
        out.verify = [this](const celeritas::Credentials& credentials) {
            return verify(credentials);
        };
        out.operations = std::move(options.operations);
        if (const auto& listen = options.settings.listen) {
            out.remote =
                celeritas::RemoteListener{.address = listen->address, .port = listen->port};
        }
        out.log = log;
        auto started = celeritas::Node::start(std::move(out));
        if (!started.node) {
            return "the entrance for other services did not open (" +
                   std::string(celeritas::to_string(started.error)) + "): " + started.detail;
        }
        node = std::move(started.node);

        portus::ServiceSessionOptions keep;
        keep.client_id = std::move(options.settings.client_id);
        keep.client_secret = std::move(options.settings.client_secret);
        keep.key_sha256 = key_sha256;
        keep.call = [this](portus::ServiceLinkOperation operation, const std::string& service_auth,
                           const portus::Json& params, std::chrono::milliseconds wait) {
            return ask_cernere(operation, service_auth, params, wait);
        };
        keep.changed = [this] { node->recheck_peers(); };
        keep.log = log;
        keep.answer_within = kCernereAnswers;
        session = std::make_unique<portus::ServiceSession>(trust, std::move(keep));
        session->start();
        write("open to other services, key " + key_sha256);
        return std::nullopt;
    }
};

ServiceLink::ServiceLink(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
ServiceLink::~ServiceLink() = default;

Expected<std::unique_ptr<ServiceLink>, std::string> ServiceLink::open(LinkOptions options) {
    auto identity = make_identity(options.settings.private_key_pem);
    if (!identity) return Unexpected(std::string("the key for other services cannot be read"));
    try {
        auto impl = std::make_unique<Impl>(options, std::move(identity->key_sha256));
        if (auto error = impl->start(std::move(options), std::move(identity->certificate_pem)))
            return Unexpected(*std::move(error));
        return std::unique_ptr<ServiceLink>(new ServiceLink(std::move(impl)));
    } catch (const std::invalid_argument& error) {
        return Unexpected(std::string("the entrance for other services: ") + error.what());
    }
}

const std::string& ServiceLink::key_sha256() const noexcept { return impl_->key_sha256; }
bool ServiceLink::registered() const { return impl_->session->open(); }
std::uint16_t ServiceLink::remote_port() const { return impl_->node->remote_port(); }
bool ServiceLink::take_activity() noexcept {
    return impl_->active.exchange(false, std::memory_order_relaxed);
}

} // namespace anatomia::service
