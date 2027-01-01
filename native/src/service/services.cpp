// Domain: delivery-surface
// @spec つなぎ方
#include "service/services.hpp"

#include "project/analysis_desk.hpp"
#include "service/code_graph.hpp"
#include "service/domain_map.hpp"
#include "service/entrance.hpp"
#include "service/jobs.hpp"
#include "service/link.hpp"
#include "service/scene_graph.hpp"
#include "service/scene_source.hpp"
#include "service/symbol_search.hpp"

#include <celeritas/chain_service.hpp>

#include <span>
#include <utility>
#include <vector>

namespace anatomia::service {
namespace {
// Each job has a thread that mostly waits.
constexpr std::size_t kMostJobs = 32;

project::AnalysisDeskOptions desk_options(const ServicesOptions& options) {
    project::AnalysisDeskOptions out;
    out.manager.home_dir = options.home_dir;
    out.manager.analyze_options.quiet = true;
    return out;
}
} // namespace

struct Services::Impl {
    project::AnalysisDesk desk;
    Jobs jobs{kMostJobs};
    celeritas::ChainService chains;
    std::unique_ptr<ServiceLink> link;

    explicit Impl(const ServicesOptions& options)
        : desk(desk_options(options)), chains(chain_options(options)) {
        jobs.attach(chains.advancer());
    }
    ~Impl() {
        // No new request, then no body, then no result to send.
        link.reset();
        jobs.close();
        chains.stop();
    }
    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    celeritas::ChainServiceOptions chain_options(const ServicesOptions& options) {
        celeritas::ChainServiceOptions out;
        out.log = options.log;
        out.stop = [this](const portus::ChainKey& key, std::span<const std::string>) {
            jobs.stop(key);
        };
        return out;
    }

    std::vector<celeritas::Operation> operations() {
        const auto exists = [this](const std::string& project) {
            return desk.find(project).has_value();
        };
        std::vector<celeritas::ChainEntrance> out;
        out.push_back(make_entrance(offer_domain_map(desk), jobs, exists));
        out.push_back(make_entrance(offer_code_graph(desk), jobs, exists));
        out.push_back(make_entrance(offer_symbol_search(desk), jobs, exists));
        out.push_back(
            make_entrance(offer_scene_graph(desk, make_scene_source(desk)), jobs, exists));
        return job_operations(chains, std::move(out));
    }
};

Services::Services(std::unique_ptr<Impl> impl) : impl_(std::move(impl)) {}
Services::~Services() = default;

Expected<std::unique_ptr<Services>, std::string> Services::open(ServicesOptions options) {
    auto impl = std::make_unique<Impl>(options);
    auto link = ServiceLink::open({.settings = std::move(options.settings),
                                   .operations = impl->operations(),
                                   .log = std::move(options.log),
                                   .local_name = std::move(options.local_name),
                                   .cernere_local_name = std::move(options.cernere_local_name)});
    if (!link) return Unexpected(link.error());
    impl->link = std::move(*link);
    return std::unique_ptr<Services>(new Services(std::move(impl)));
}

bool Services::take_activity() noexcept {
    const bool asked = impl_->link->take_activity();
    return impl_->jobs.active() > 0 || asked;
}

} // namespace anatomia::service
