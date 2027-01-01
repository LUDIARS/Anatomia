// Domain: delivery-surface
// @spec 認証と認可 / 要求を拒否する code
#pragma once

#include "common/expected.hpp"
#include "service/arguments.hpp"
#include "service/contract.hpp"
#include "service/jobs.hpp"

#include <celeritas/chain_service.hpp>

#include <chrono>
#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::service {

// A request that was read in full: which project it is about and what answers it.
struct Prepared {
    std::string project;
    Jobs::Body body;
};

// One chain operation as its definition in spec/interface declares it.
struct Offer {
    OperationNumber number{};
    // The name of the root unit.
    std::string name;
    std::chrono::milliseconds timeout{900'000};
    std::chrono::milliseconds retain{3'600'000};
    // Units and depth that every request needs, the root included.
    std::size_t units = 1;
    std::size_t depth = 1;
    std::size_t per_project = 4;
    // Services that may call. Cernere only decides who may connect at all.
    std::vector<std::string_view> callers;
    // Reads the request. Does nothing else, so it runs both for the check and for the start.
    std::function<Prepared(Arguments& arguments)> prepare;
};

// Bind the offer to the ledger. A project that `exists` denies reads like one that is not allowed.
[[nodiscard]] celeritas::ChainEntrance make_entrance(
    Offer offer, Jobs& jobs, std::function<bool(const std::string& project)> exists);

// Serialize admission through begin across all operations sharing a Jobs pool.
[[nodiscard]] std::vector<celeritas::Operation> job_operations(
    celeritas::ChainService& chains, std::vector<celeritas::ChainEntrance> entrances);

} // namespace anatomia::service
