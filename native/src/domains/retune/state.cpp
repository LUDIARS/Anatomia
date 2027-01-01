#include "domains/retune/state.hpp"

#include "common/environment.hpp"
#include "domains/retune/artifacts.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>

#include <exception>
#include <utility>

namespace anatomia::domains::retune {

namespace {
std::filesystem::path state_path(std::string_view repo) {
    return detail::child(detail::directory(repo, ".anatomia"), "retune-state.json");
}
} // namespace

RetuneState load_state(std::string_view repo_path, std::string_view project) {
    const RetuneState fresh{std::string(project), 0, std::nullopt, {}};
    try {
        const auto text = detail::read(state_path(repo_path));
        if (!text || text->starts_with("\xef\xbb\xbf")) return fresh;
        const auto doc = lapilli::json::parse(*text);
        const auto* stored_project = doc.at("project").get_ptr<const std::string*>();
        if (!stored_project || std::string_view{*stored_project} != project ||
            !doc.at("history").is_array())
            return fresh;
        auto state = fresh;
        state.iterations = detail::count_field(doc, "iterations");
        if (doc.contains("lastRunAt")) state.last_run_at = doc.at("lastRunAt").get<std::string>();
        for (const auto& row : doc.at("history"))
            state.history.push_back(
                {detail::count_field(row, "iteration"), detail::count_field(row, "domains"),
                 detail::count_field(row, "modules"), detail::count_field(row, "unassigned")});
        return state;
    } catch (const std::exception&) {
        return fresh;
    }
}

Expected<std::monostate, RetuneDiagnostic> save_state(std::string_view repo_path,
                                                      const RetuneState& state) {
    try {
        auto history = Json::array();
        for (const auto& entry : state.history) {
            history.push_back({{"iteration", entry.iteration},
                               {"domains", entry.domains},
                               {"modules", entry.modules},
                               {"unassigned", entry.unassigned}});
        }
        Json doc{{"version", RetuneState::kVersion},
                 {"project", state.project},
                 {"iterations", state.iterations},
                 {"history", std::move(history)}};
        if (state.last_run_at) doc["lastRunAt"] = *state.last_run_at;
        detail::write_json(state_path(repo_path), doc);
        return std::monostate{};
    } catch (const std::exception& error) {
        return Unexpected(RetuneDiagnostic{RetuneError::FileSystem, error.what()});
    }
}

double halt_after_iterations() {
    const auto raw = anatomia::read_environment_variable("RETUNE_HALT_AFTER");
    return raw ? lapilli::js_math::js_to_number(*raw) : 2;
}

RetuneState record_pass(const RetuneState& state, const Taxonomy& taxonomy,
                        std::optional<std::string_view> at) {
    auto next = state;
    ++next.iterations;
    if (at) next.last_run_at = *at;
    std::size_t modules = 0;
    for (const auto& domain : taxonomy.domains) modules += domain.modules.size();
    next.history.push_back({next.iterations, taxonomy.domains.size(), modules,
                            taxonomy.unassigned ? taxonomy.unassigned->count : 0});
    return next;
}

bool should_halt_for_human(const RetuneState& state) {
    return static_cast<double>(state.iterations) >= halt_after_iterations();
}

} // namespace anatomia::domains::retune
