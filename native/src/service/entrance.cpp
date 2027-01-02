// Domain: delivery-surface
// @spec 認証と認可 / 要求を拒否する code
#include "service/entrance.hpp"

#include <algorithm>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

namespace anatomia::service {
namespace {
portus::ChainOperation declare(const Offer& offer) {
    portus::ChainOperation out;
    out.operation = static_cast<std::uint16_t>(offer.number);
    out.contract_version = kContractVersion;
    out.root_name = offer.name;
    out.timeout_ms = offer.timeout.count();
    out.retain_ms = offer.retain.count();
    out.cancellable = true;
    out.read_only = true;
    out.required_units = offer.units;
    out.required_depth = offer.depth;
    return out;
}

portus::ChainKey key_of(const celeritas::Request& request) {
    const auto& context = request.params.at("ctx");
    return {.service = request.caller.service,
            .chain = context.at("chain").as_string(),
            .call = context.at("call").as_string()};
}
} // namespace

celeritas::ChainEntrance make_entrance(Offer offer, Jobs& jobs,
                                       std::function<bool(const std::string&)> exists) {
    celeritas::ChainEntrance out;
    out.declaration = declare(offer);
    out.errors = kContractErrors;
    const auto shared = std::make_shared<const Offer>(std::move(offer));
    const auto slot_of = [number = out.declaration.operation](const std::string& project) {
        return Jobs::Slot{.operation = number, .project = project};
    };
    out.check = [shared, slot_of, &jobs, exists = std::move(exists)](
                    const celeritas::Request& request) -> std::optional<celeritas::Refusal> {
        if (std::ranges::find(shared->callers, request.caller.service) == shared->callers.end())
            return refusal(ServiceError::Forbidden, "not allowed");
        Arguments arguments(request.params);
        const auto prepared = shared->prepare(arguments);
        if (auto problem = arguments.problem(); !problem.empty())
            return refusal(ServiceError::InvalidArgument, std::move(problem));
        if (!exists(prepared.project)) return refusal(ServiceError::Forbidden, "not allowed");
        if (!jobs.has_room(key_of(request), slot_of(prepared.project), shared->per_project)) {
            return celeritas::Refusal{.code = static_cast<std::uint16_t>(portus::ChainError::busy),
                                      .retryable = true,
                                      .message = "too many of these at once",
                                      .diagnostics = {}};
        }
        return std::nullopt;
    };
    out.begin = [shared, slot_of, &jobs](const portus::ChainKey& key,
                                         const celeritas::Request& request) {
        Arguments arguments(request.params);
        auto prepared = shared->prepare(arguments);
        jobs.run(key, slot_of(prepared.project), std::move(prepared.body));
    };
    return out;
}

std::vector<celeritas::Operation> job_operations(celeritas::ChainService& chains,
                                                 std::vector<celeritas::ChainEntrance> entrances) {
    const auto admission = std::make_shared<std::mutex>();
    std::vector<std::uint16_t> numbers;
    for (const auto& entrance : entrances) numbers.push_back(entrance.declaration.operation);

    auto operations = chains.operations(std::move(entrances));
    for (auto& operation : operations) {
        if (!operation.handle || std::ranges::find(numbers, operation.number) == numbers.end())
            continue;
        operation.handle = [admission, handle = std::move(operation.handle)](
                               celeritas::Request&& request, celeritas::Reply reply) {
            // Celeritas checks capacity and begins the admitted work in separate callbacks.
            const std::lock_guard lock(*admission);
            handle(std::move(request), std::move(reply));
        };
    }
    return operations;
}

} // namespace anatomia::service
