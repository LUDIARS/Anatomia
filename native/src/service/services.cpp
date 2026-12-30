// Domain: delivery-surface
// @spec つなぎ方
#include "service/services.hpp"

#include "service/link.hpp"

#include <celeritas/chain_service.hpp>

#include <utility>

namespace anatomia::service {
namespace {
celeritas::ChainServiceOptions chain_options(const ServicesOptions& options) {
    celeritas::ChainServiceOptions out;
    out.log = options.log;
    return out;
}
} // namespace

struct Services::Impl {
    celeritas::ChainService chains;
    std::unique_ptr<ServiceLink> link;

    explicit Impl(const ServicesOptions& options) : chains(chain_options(options)) {}
    ~Impl() {
        link.reset();
        chains.stop();
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;
};

Services::Services(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Services::~Services() = default;

Expected<std::unique_ptr<Services>, std::string> Services::open(ServicesOptions options) {
    auto impl = std::make_unique<Impl>(options);
    auto link = ServiceLink::open({.settings = std::move(options.settings),
                                   .operations = impl->chains.operations({}),
                                   .log = std::move(options.log),
                                   .local_name = std::move(options.local_name),
                                   .cernere_local_name = std::move(options.cernere_local_name)});
    if (!link) return Unexpected(link.error());
    impl->link = std::move(*link);
    return std::unique_ptr<Services>(new Services(std::move(impl)));
}

bool Services::take_activity() noexcept { return impl_->link->take_activity(); }

} // namespace anatomia::service
