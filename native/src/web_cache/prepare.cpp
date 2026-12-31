#include "web_cache/prepare.hpp"

#include "core/analyze.hpp"
#include "entrypoints/config.hpp"
#include "integral/scene.hpp"
#include "knowledge/application/manager_port.hpp"
#include "knowledge/application/service.hpp"
#include "obs/vestigium.hpp"
#include "project/cache.hpp"
#include "project/job_queue.hpp"
#include "project/manager.hpp"
#include "scenes/canonical.hpp"
#include "screens/detect.hpp"
#include "web/export/vis_data.hpp"
#include "web_cache/build.hpp"
#include "web_cache/domain_correspondence.hpp"
#include "web_cache/domain_locator_comments.hpp"
#include "web_cache/domain_locator_store.hpp"
#include "web_cache/store.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <memory>
#include <span>
#include <stdexcept>
#include <utility>

namespace anatomia::web_cache {
namespace {
constexpr std::size_t kLoggedPaths = 10;

// The value of a step, or its message as the exception that ends the run.
template <class Result>
auto take(Result result) {
    if (!result) throw std::runtime_error(result.error().message);
    return std::move(*result);
}

// Everything that a run needs of the project once the manager is free again.
struct Inputs {
    std::string cache_dir;
    std::string fingerprint;
    project::ProjectManager::Context context;
    knowledge::SceneInspection scenes;
    integral::SceneModel scene_model;
    screens::ScreenGraph screens;
    knowledge::KnowledgeGraph knowledge;
    knowledge::DomainCorrespondenceQuery correspondence;
};

Inputs read_inputs(project::ProjectManager& manager, const std::string& id) {
    Inputs inputs;
    inputs.context = take(manager.get_context(id));
    inputs.fingerprint = take(source_fingerprint(manager, id));
    auto service = take(knowledge::KnowledgeApplicationService::create(
        take(knowledge::knowledge_port_from_manager(manager, id))));
    inputs.scenes = take(service.scenes().query());
    if (inputs.scenes.stale)
        throw std::runtime_error("scene manifest is stale: " +
                                 lapilli::text::js_join(inputs.scenes.stale_reasons, ", "));
    inputs.scene_model = scenes::scene_model_from_inspection(inputs.scenes);
    auto screens = screens::detect_screens(*inputs.context);
    if (!screens) throw std::runtime_error(std::string{screens::to_string(screens.error())});
    inputs.screens = std::move(*screens);
    inputs.knowledge = take(service.domains().state());
    inputs.cache_dir = take(manager.cache().dir_for(id));
    inputs.correspondence =
        take(prepare_domain_correspondence(inputs.cache_dir, inputs.knowledge));
    return inputs;
}

void log_unavailable(const std::string& id, std::span<const std::string> files) {
    if (files.empty()) return;
    const auto named = files.first(std::min(files.size(), kLoggedPaths));
    obs::vg_write("warn", "domain locator source comments unavailable",
                  {{"projectId", id},
                   {"count", files.size()},
                   {"paths", std::vector<std::string>(named.begin(), named.end())}});
}

Json run(project::ProjectManager& manager, std::recursive_mutex& gate, const std::string& id,
         const std::function<void(std::string_view)>& set_phase) {
    set_phase("analyzing");
    Inputs inputs;
    {
        const std::scoped_lock lock(gate);
        inputs = read_inputs(manager, id);
    }
    set_phase("building views");
    const auto build = take(build_web_cache(*inputs.context,
                                            {.project_id = id,
                                             .scene_model = &inputs.scene_model,
                                             .scene_inspection = &inputs.scenes,
                                             .screen_graph = &inputs.screens,
                                             .correspondence = &inputs.correspondence,
                                             .knowledge_state = &inputs.knowledge}));
    set_phase("writing");
    const auto prepared_at = project::iso_timestamp(project::epoch_milliseconds());
    const auto manifest = take(write_web_cache(
        inputs.cache_dir, {id, inputs.fingerprint, prepared_at}, build.bundle, &build.slices));
    const auto comments = read_locator_comments(*inputs.context);
    log_unavailable(id, comments.unavailable);
    const auto located =
        build_domain_locator(*inputs.context, build.business, build.program, comments.comments);
    take(write_domain_locator(inputs.cache_dir, {id, inputs.fingerprint, prepared_at}, located));
    return {{"views", manifest.at("views").size()}, {"counts", manifest.at("counts")}};
}
} // namespace

CacheResult<std::string> source_fingerprint(project::ProjectManager& manager,
                                            const std::string& project_id) {
    const auto project = manager.get(project_id);
    if (!project)
        return Unexpected{CacheError{"no such project \"" + project_id + "\""}};
    const auto sources = manager.fingerprint(project_id);
    if (!sources) return Unexpected{CacheError{sources.error().message}};
    const auto entries = entrypoints::compute_entry_point_config_revision(project->root_path);
    if (!entries) return Unexpected{CacheError{entries.error().message}};
    try {
        return lapilli::crypto::sha256_hex(*sources + '\0' + *entries);
    } catch (const lapilli::crypto::CryptoError& error) {
        return Unexpected{CacheError{error.what()}};
    }
}

CacheResult<Json> prepare_web_cache(project::ProjectManager& manager, std::recursive_mutex& gate,
                                    const std::string& project_id,
                                    const std::function<void(std::string_view)>& set_phase) {
    try {
        return run(manager, gate, project_id, set_phase);
    } catch (const std::exception& error) {
        return Unexpected{CacheError{error.what()}};
    }
}

} // namespace anatomia::web_cache
