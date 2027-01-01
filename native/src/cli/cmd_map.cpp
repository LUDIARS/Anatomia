#include "cli/common_args.hpp"
#include "cli/map_scope.hpp"
#include "map/format.hpp"
#include "map/search.hpp"
#include "project/map_sources.hpp"
#include "project/paths.hpp"
#include "project/registry.hpp"
#include "web_cache/domain_locator_store.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/json.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace anatomia::cli {
namespace {
struct MapArgs {
    std::string action;
    std::string repo;
    MapScope scope;
    std::optional<std::string> query;
    std::optional<double> limit;
    std::optional<double> offset;
    std::optional<std::string> layer;
    std::optional<std::string> name;
    bool json = false;
    bool refresh = false;
};

Unexpected<Error> invalid(const std::string& message) {
    return Unexpected{Error{"anatomia: " + message}};
}
template <class T>
Expected<T, Error> checked(map::MapResult<T> result) {
    if (!result) return Unexpected{Error{result.error().message}};
    return std::move(result).value();
}

// Reads one flag and its value. The result is the diagnostic, without its prefix.
std::optional<std::string> read_flag(MapArgs& out, const std::string& flag,
                                     const std::function<std::optional<std::string>()>& next) {
    if (flag == "--project" || flag == "-p" || flag == "--repo" || flag == "-r") {
        const bool project = flag == "--project" || flag == "-p";
        const auto value = next();
        if (!value || value->empty() || value->starts_with('-'))
            return project ? "map --project requires an id" : "map --repo requires a path";
        if (project)
            out.scope.projects.push_back(*value);
        else
            out.repo = *(out.scope.repo = *value);
    } else if (flag == "--json" || flag == "-j") {
        out.json = true;
    } else if (flag == "--refresh") {
        out.refresh = true;
    } else if (flag == "--limit") {
        out.limit = safe_integer(next());
        if (!out.limit || *out.limit <= 0) return "map --limit requires a positive integer";
    } else if (flag == "--offset") {
        out.offset = safe_integer(next());
        if (!out.offset || *out.offset < 0) return "map --offset requires a nonnegative integer";
    } else if (flag == "--layer") {
        out.layer = next();
        if (out.layer != "business" && out.layer != "program")
            return "map --layer requires business or program";
    } else if (flag == "--name") {
        out.name = next();
        if (!out.name || out.name->empty()) return "map --name requires a value";
    } else if (!flag.starts_with('-') && !out.query) {
        out.query = flag;
    } else {
        return "Unknown map option \"" + flag + "\"";
    }
    return std::nullopt;
}

Expected<MapArgs, Error> parse(Arguments args) {
    MapArgs out;
    if (!args.empty()) {
        out.action = args.front();
        args = args.subspan(1);
    }
    constexpr std::array<std::string_view, 5> kActions{"search", "show", "domains", "functions",
                                                       "function"};
    if (!std::ranges::contains(kActions, out.action))
        return invalid("Unknown map action \"" + out.action +
                       "\". Expected: search | show | domains | functions | function");
    auto cwd = project::path::resolve(".");
    if (!cwd) return invalid(std::string{node_path::to_string(cwd.error())});
    out.repo = std::move(*cwd);
    const auto next = [&]() -> std::optional<std::string> {
        if (args.empty()) return std::nullopt;
        std::string word{args.front()};
        args = args.subspan(1);
        return word;
    };
    while (const auto flag = next())
        if (const auto problem = read_flag(out, *flag, next)) return invalid(*problem);
    if (out.action == "search" && lapilli::text::js_trim(out.query.value_or("")).empty())
        return invalid("map search requires a query: anatomia map search \"<指示文>\"");
    if (out.action == "show" && !out.query && out.scope.projects.empty() && !out.scope.repo)
        return invalid("map show requires a project id: anatomia map show <project>");
    if (out.action.starts_with("function") && out.query.value_or("").empty())
        return invalid("map " + out.action + " requires a domain id or function anchor");
    return out;
}

Result search(const MapArgs& args) {
    const auto query = lapilli::text::js_trim(args.query.value_or(""));
    const auto sources = resolve_map_sources(args.scope);
    if (!sources) return Unexpected{sources.error()};
    map::LoadBundleOptions options;
    options.refresh = args.refresh;
    const auto bundle = checked(map::load_domain_map_bundle(*sources, options));
    if (!bundle) return Unexpected{bundle.error()};
    const auto hits = checked(map::search_domain_map(
        bundle->index, query,
        {.limit = args.limit.value_or(map::kDefaultSearchLimit), .projects = {}}));
    if (!hits) return Unexpected{hits.error()};
    if (args.json) {
        auto rows = lapilli::Json::array();
        for (const auto& hit : *hits) {
            auto row = checked(map::encode_hit(hit));
            if (!row) return Unexpected{row.error()};
            rows.push_back(std::move(*row));
        }
        return json_output({{"query", query},
                            {"projects", bundle->index.projects},
                            {"hits", std::move(rows)},
                            {"notes", bundle->notes}});
    }
    auto text = checked(map::format_search_hits(query, *hits));
    if (!text) return Unexpected{text.error()};
    return Output{std::move(*text)};
}

Result show(const MapArgs& args) {
    const auto wanted = args.query                    ? args.query
                        : args.scope.projects.empty() ? std::nullopt
                                                      : std::optional{args.scope.projects.front()};
    MapScope scope{args.scope.repo, {}};
    if (wanted && !wanted->empty()) scope.projects = {*wanted};
    const auto sources = resolve_map_sources(scope);
    if (!sources) return Unexpected{sources.error()};
    if (sources->empty()) return Output{"no such project \"" + wanted.value_or("") + "\"", 1};
    const auto found = std::ranges::find_if(
        *sources, [&](const auto& source) { return wanted && source.id == *wanted; });
    map::LoadBundleOptions options;
    options.refresh = args.refresh;
    const auto project = checked(
        map::load_project_domain_map(found == sources->end() ? sources->front() : *found, options));
    if (!project) return Unexpected{project.error()};
    if (args.json) {
        const auto json = checked(map::encode_project_map(*project));
        return json ? json_output(*json) : Result{Unexpected{json.error()}};
    }
    auto text = checked(map::format_project_map(*project));
    if (!text) return Unexpected{text.error()};
    return Output{std::move(*text)};
}

// Reads the prepared catalog. An answer it cannot give is ordinary output with exit code 1.
Result navigate(const MapArgs& args) {
    const auto sources = resolve_map_sources(args.scope);
    if (!sources) return Unexpected{sources.error()};
    if (sources->size() != 1 || sources->front().cache_dir.value_or("").empty())
        return Output{"map navigation requires one registered --project <id>", 1};
    const auto& dir = *sources->front().cache_dir;
    const auto subject = args.query.value_or("");
    const auto found = args.action == "domains" ? web_cache::list_prepared_domains(dir)
                       : args.action == "functions"
                           ? web_cache::list_prepared_functions(dir, {.domain_id = subject,
                                                                      .limit = args.limit,
                                                                      .offset = args.offset,
                                                                      .layer = args.layer,
                                                                      .name = args.name})
                           : web_cache::find_prepared_function(dir, subject);
    if (!found) return Output{found.error().message, 1};
    if (args.json) return json_output(*found);
    return Output{lapilli::json::stringify(*found)};
}

Result run(const MapArgs& args) {
    if (args.action == "show") return show(args);
    return args.action == "search" ? search(args) : navigate(args);
}
} // namespace

std::optional<double> safe_integer(const std::optional<std::string>& word) {
    constexpr double kMaxSafeInteger = 9007199254740991;
    if (!word) return std::nullopt;
    const auto value = lapilli::js_math::js_to_number(*word);
    if (!std::isfinite(value) || std::trunc(value) != value || std::abs(value) > kMaxSafeInteger)
        return std::nullopt;
    return value;
}

Expected<std::string, Error> checkout_id(std::string_view resolved_path) {
    const auto id = project::slug(project::path::basename(resolved_path));
    if (!id) return Unexpected{Error{id.error().message}};
    return id->empty() ? std::string{"repo"} : *id;
}

Expected<std::vector<map::MapProjectSource>, Error> resolve_map_sources(const MapScope& scope) {
    if (scope.repo) {
        auto root = project::path::resolve(*scope.repo);
        if (!root) return Unexpected{Error{std::string{node_path::to_string(root.error())}}};
        auto id = checkout_id(*root);
        if (!id) return Unexpected{id.error()};
        map::MapProjectSource source;
        source.id = std::move(*id);
        source.root_path = std::move(*root);
        return std::vector{std::move(source)};
    }
    auto manager = project::ProjectManager::load();
    if (!manager) return Unexpected{Error{manager.error().message}};
    std::vector<std::string> wanted;
    for (const auto& requested : scope.projects) {
        auto id = manager->resolve_id(requested);
        if (!id) return Unexpected{Error{id.error().message}};
        wanted.push_back(std::move(*id));
    }
    auto sources = project::map_sources(*manager);
    if (!sources) return Unexpected{Error{sources.error().message}};
    std::erase_if(*sources, [&](const auto& source) {
        return !wanted.empty() && !std::ranges::contains(wanted, source.id);
    });
    return std::move(sources).value();
}

Result cmd_map(Arguments argv) {
    const auto args = parse(argv);
    if (!args) return Unexpected{args.error()};
    const auto project = args->scope.projects.empty()
                             ? std::nullopt
                             : std::optional<std::string_view>{args->scope.projects.front()};
    return observed("map", {}, args->repo, project, [&] { return run(*args); });
}
} // namespace anatomia::cli
