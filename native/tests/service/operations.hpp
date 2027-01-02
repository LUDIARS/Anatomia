// Domain: delivery-surface
// Anatomia's whole entrance over projects made for the test, and what a caller sees of a chain.
#pragma once

#include "fs/test_tree.hpp"
#include "project/manager.hpp"
#include "service/entrance.hpp"
#include "service/jobs.hpp"
#include "service/link.hpp"
#include "service/services.hpp"
#include "support.hpp"

#include <lapilli/fs.hpp>

#include <celeritas/chain_client.hpp>
#include <celeritas/chain_service.hpp>

#include <future>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace anatomia::service::test {

// How a chain ended, with its units by name (and key, where units share a name).
struct Outcome {
    celeritas::ChainEnd end{};
    portus::ChainState state{};
    std::optional<celeritas::Refused> refused;
    Json data;
    std::map<std::string, portus::ChainUnit> units;

    [[nodiscard]] const portus::ChainUnit& unit(const std::string& name) const {
        const auto found = units.find(name);
        if (found == units.end()) throw std::runtime_error("no unit " + name);
        return found->second;
    }
    [[nodiscard]] const Json& result(const std::string& name) const {
        const auto& result = unit(name).result;
        if (!result) throw std::runtime_error("no result of " + name);
        return *result;
    }
    // The error of the unit, or empty.
    [[nodiscard]] std::string failure(const std::string& name) const {
        const auto& error = unit(name).error;
        return error ? error->kind : "";
    }
    [[nodiscard]] int code() const { return refused ? refused->code : 0; }
};

// One chain that the caller follows to its end.
class Call {
public:
    Call(celeritas::Peer peer, celeritas::ChainRequest request)
        : chains_(
              std::move(peer),
              {.first_retry_ms = 20, .longest_retry_ms = 200, .give_up_ms = 30'000, .now_ms = {}}) {
        id_ = chains_.start(
            std::move(request),
            {.advanced = [this](const portus::ChainCall&,
                                const portus::ChainEnvelope&) { answered = true; },
             .ended =
                 [this](const portus::ChainCall& call, celeritas::ChainEnd end,
                        const std::optional<celeritas::Refused>& refused) {
                     Outcome out{.end = end,
                                 .state = call.state(),
                                 .refused = refused,
                                 .data = call.data().value_or(Json()),
                                 .units = {}};
                     for (const auto& [id, unit] : call.units())
                         out.units.emplace(
                             unit.key.empty() ? unit.name : unit.name + ":" + unit.key, unit);
                     promise_.set_value(std::move(out));
                     finished = true;
                 },
             .cancel_answered = {}});
    }
    ~Call() { chains_.stop(); }
    Call(const Call&) = delete;
    Call& operator=(const Call&) = delete;

    void cancel() { chains_.cancel(id_, "test"); }
    [[nodiscard]] Outcome wait() {
        if (outcome_.wait_for(40s) != std::future_status::ready)
            throw std::runtime_error("the chain did not end");
        return outcome_.get();
    }
    // Whether anything of the chain came back.
    std::atomic<bool> answered{false};
    std::atomic<bool> finished{false};

private:
    std::promise<Outcome> promise_;
    std::future<Outcome> outcome_ = promise_.get_future();
    celeritas::ChainClient chains_;
    celeritas::ChainClient::Id id_ = 0;
};

// The keys, Cernere and the one service that calls. The entrance is opened by who uses it.
class Station {
public:
    Key own;
    FakeCernere cernere{own.fingerprint};
    const std::string local_name = unique_name("anatomia");
    std::unique_ptr<Caller> caller;

    explicit Station(std::string service) : service_(std::move(service)) {
        caller = std::make_unique<Caller>(
            service_, own.fingerprint,
            celeritas::PeerAddress{.service = "anatomia", .local_name = local_name, .url = {}});
        cernere.set_peers({{service_, {.fingerprint = caller->key.fingerprint}}});
    }

    [[nodiscard]] celeritas::ChainRequest request(std::uint16_t operation, Json params) const {
        static std::atomic<int> next{0};
        celeritas::ChainRequest out;
        out.operation = operation;
        out.params = std::move(params);
        out.context.chain = "t-" + std::to_string(++next);
        out.timing = {.wait_ms = 1000, .timeout_ms = 60'000, .margin_ms = 2000};
        out.credentials = [this](std::uint16_t) {
            return celeritas::ChainCredentials{
                .service_auth = cernere.credential(service_, "anatomia", caller->key.fingerprint),
                .subject_auth = {}};
        };
        return out;
    }
    [[nodiscard]] Outcome run(std::uint16_t operation, Json params) const {
        return Call(caller->peer(), request(operation, std::move(params))).wait();
    }

private:
    const std::string service_;
};

// An entrance with the one operation that the test offers. It knows every project.
class Bench : public Station {
public:
    Jobs jobs;
    celeritas::ChainService chains;
    std::unique_ptr<ServiceLink> link;

    explicit Bench(Offer offer, std::size_t max_jobs = 3)
        : Station("praeforma"),
          jobs(max_jobs),
          chains({.stop = [this](const portus::ChainKey& key,
                                 std::span<const std::string>) { jobs.stop(key); },
                  .log = {}}) {
        jobs.attach(chains.advancer());
        std::vector<celeritas::ChainEntrance> entrances;
        entrances.push_back(
            make_entrance(std::move(offer), jobs, [](const std::string&) { return true; }));
        auto opened = ServiceLink::open({.settings = settings_for(own, cernere),
                                         .operations = job_operations(chains, std::move(entrances)),
                                         .log = {},
                                         .local_name = local_name,
                                         .cernere_local_name = cernere.local_name});
        if (!opened) throw std::runtime_error(opened.error());
        link = std::move(*opened);
    }
    ~Bench() {
        caller.reset();
        link.reset();
        jobs.close();
        chains.stop();
    }
    Bench(const Bench&) = delete;
    Bench& operator=(const Bench&) = delete;
};

// Register the folder `name` of the tree. Gives the project id.
inline std::string add_project(const fs::test::TestTree& tree, const std::string& home,
                               const std::string& name) {
    project::ProjectManagerOptions options;
    options.home_dir = home;
    auto manager = project::ProjectManager::load(options);
    project::ProjectInput input;
    input.name = name;
    input.root_path = lapilli::fs::to_utf8(tree.file(name));
    const auto project = manager->add_project(input);
    LAPILLI_CHECK(project);
    return project->id;
}

// All that Anatomia offers, over projects made for the test.
class Operations : public Station {
public:
    fs::test::TestTree tree;
    const std::string home = lapilli::fs::to_utf8(tree.file("home"));
    std::unique_ptr<Services> services;

    explicit Operations(std::string service = "praeforma") : Station(std::move(service)) {
        auto opened = Services::open({.settings = settings_for(own, cernere),
                                      .home_dir = home,
                                      .log = {},
                                      .local_name = local_name,
                                      .cernere_local_name = cernere.local_name});
        if (!opened) throw std::runtime_error(opened.error());
        services = std::move(*opened);
    }
    ~Operations() { caller.reset(); }
    Operations(const Operations&) = delete;
    Operations& operator=(const Operations&) = delete;

    std::string add_project(const std::string& name) { return test::add_project(tree, home, name); }
};

} // namespace anatomia::service::test
