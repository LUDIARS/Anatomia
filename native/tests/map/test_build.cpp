// @spec feature: ドメインマップと検索
// The recorded builds: scripts/native/dump/03-map-build.mjs writes the golden file.
#include "../fs/test_tree.hpp"
#include "common/js/text.hpp"
#include "domains/program/config.hpp"
#include "map/bundle.hpp"
#include "map/content_sources.hpp"
#include "map/links.hpp"
#include "map/path_hints.hpp"
#include "map/project_codes.hpp"
#include "map/project_roots.hpp"
#include "map/sources.hpp"

#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <algorithm>
#include <filesystem>
#include <stdexcept>

namespace anatomia::map {
namespace {
using fs::test::TestTree;
using lapilli::Json;

const Json& golden() {
    static const auto data = lapilli::json::parse_strict(lapilli::fs::read_file_or_throw(
        "native/tests/golden/03/map/build.json", lapilli::unlimited));
    return data;
}
std::string text_of(const Json& value) { return lapilli::json::stringify(value); }
template <class T, class E>
T take(Expected<T, E> result) {
    if (!result) throw lapilli::test::Failure(std::string{result.error().message});
    return std::move(result).value();
}
template <class T>
Json nullable(const std::optional<T>& value) {
    return value ? Json(*value) : Json(nullptr);
}
std::string replaced(std::string text, std::string_view from, std::string_view to) {
    for (std::size_t at = 0; (at = text.find(from, at)) != std::string::npos; at += to.size())
        text.replace(at, from.size(), to);
    return text;
}
std::string path_in(const TestTree& tree, std::string_view name) {
    return lapilli::fs::to_utf8(tree.file(name));
}

std::vector<ProjectCode> roster() {
    std::vector<ProjectCode> out;
    for (const auto& row : golden().at("roster"))
        out.push_back({row.at("id"), row.at("name"), row.at("code")});
    return out;
}

LAPILLI_TEST("Maps built from the declarations of a repository") {
    for (const auto& test : golden().at("builds")) {
        const TestTree tree;
        for (const auto& [path, text] : test.at("files").items())
            tree.write(path, text.get<std::string>());
        MapProjectInput project{"self", tree.root(), std::nullopt};
        if (test.contains("ontology"))
            project.ontology_dir = path_in(tree, test.at("ontology").get<std::string>());
        BuildProjectMapOptions options;
        options.now = [] { return std::string{"2026-09-05T00:00:00.000Z"}; };
        if (test.contains("roster")) options.roster.codes = roster();
        if (test.contains("rosterError")) options.roster.error = test.at("rosterError");
        const auto map = take(build_project_domain_map(project, options));
        LAPILLI_CHECK_EQ(text_of(take(encode_project_map(map))), text_of(test.at("map")));
    }
}

LAPILLI_TEST("Paths behind membership patterns") {
    for (const auto& test : golden().at("patterns")) {
        const auto pattern = test.at("pattern").get<std::string>();
        const auto hints = take(path_hints_from_pattern(pattern));
        LAPILLI_CHECK_EQ(text_of({{"pattern", pattern}, {"hints", hints}}), text_of(test));
        LAPILLI_CHECK_EQ(take(path_hint_from_pattern(pattern)).value_or(""),
                         hints.empty() ? "" : hints.front());
    }
}

LAPILLI_TEST("Links and services in a text") {
    const auto codes = roster();
    for (const auto& test : golden().at("links")) {
        const auto text = test.at("text").get<std::string>();
        auto links = Json::array();
        for (const auto& link : take(extract_links(text, codes, "self")))
            links.push_back(
                {{"project", link.project},
                 {"kind", link.kind == DomainMapLinkKind::Project ? "project" : "service"},
                 {"name", link.name},
                 {"via", link.via}});
        LAPILLI_CHECK_EQ(text_of(links), text_of(test.at("links")));
        LAPILLI_CHECK_EQ(text_of(take(http_surfaces(text))), text_of(test.at("surfaces")));
    }
}

LAPILLI_TEST("Names from Markdown") {
    for (const auto& test : golden().at("markdown")) {
        const auto text = test.at("text").get<std::string>();
        const Json actual{{"text", text},
                          {"heading", nullable(take(heading_of(text)))},
                          {"title", nullable(take(frontmatter_title_of(text)))}};
        LAPILLI_CHECK_EQ(text_of(actual), text_of(test));
    }
}

LAPILLI_TEST("Layers that contain a path") {
    const TestTree tree;
    tree.write(".anatomia/layers.json", text_of(golden().at("layers").at("config")));
    const auto config = take(domains::load_program_domain_config(tree.root()));
    for (const auto& test : golden().at("layers").at("cases"))
        LAPILLI_CHECK_EQ(text_of(take(layers_for_paths(
                             config, test.at("paths").get<std::vector<std::string>>()))),
                         text_of(test.at("layers")));
}

LAPILLI_TEST("Registered roots") {
    clear_domain_map_memo();
    const auto& expected = golden().at("roots");
    const TestTree tree;
    for (const auto& [path, text] : expected.at("files").items())
        tree.write(path, replaced(text.get<std::string>(), "<root>", tree.root()));
    auto lexical_root = tree.root();
    auto live_root = lexical_root;
#ifdef _WIN32
    // Node realpath expands the short alias for live roots. Dead roots use path.resolve.
    live_root =
        lapilli::fs::to_posix(std::filesystem::canonical(lapilli::fs::from_utf8(lexical_root)));
    std::ranges::replace(lexical_root, '\\', '/');
    const auto folded_lexical = js::to_lower(lexical_root);
    const auto folded_live = js::to_lower(live_root);
    LAPILLI_CHECK(folded_lexical && folded_live);
    lexical_root = *folded_lexical;
    live_root = *folded_live;
#endif
    for (const auto& test : expected.at("probes")) {
        const auto probe =
            take(probe_project_root(path_in(tree, test.at("name").get<std::string>())));
        auto dead = Json(nullptr);
        if (probe.dead) dead = *probe.dead == DeadRootReason::Missing ? "missing" : "emptied";
        const Json actual{{"name", test.at("name")},
                          {"dead", dead},
                          {"key", probe.key},
                          {"isMainCheckout", probe.is_main_checkout}};
        auto expected_probe = test;
        expected_probe["key"] = replaced(test.at("key").get<std::string>(), "<root>",
                                         test.at("dead").is_null() ? live_root : lexical_root);
        LAPILLI_CHECK_EQ(text_of(actual), text_of(expected_probe));
    }
    std::vector<MapProjectSource> sources;
    for (const auto& row : expected.at("ids")) {
        auto& source = sources.emplace_back();
        source.id = row.at(0);
        source.root_path = path_in(tree, row.at(1).get<std::string>());
    }
    const auto kept = take(normalize_map_sources(sources, {}));
    auto ids = Json::array();
    for (const auto at : kept.positions) ids.push_back(sources.at(at).id);
    LAPILLI_CHECK_EQ(text_of(ids), text_of(expected.at("kept")));
    LAPILLI_CHECK_EQ(text_of(kept.notes), text_of(expected.at("notes")));
    for (const auto& test : expected.at("generated"))
        LAPILLI_CHECK_EQ(is_generated_project_id(test.at(0).get<std::string>()),
                         test.at(1).get<bool>());
}

Json row(const ProjectRoster& value) {
    auto codes = Json::array();
    for (const auto& code : value.codes)
        codes.push_back({{"id", code.id}, {"name", code.name}, {"code", code.code}});
    return {{"codes", std::move(codes)}, {"error", nullable(value.error)}};
}

LAPILLI_TEST("Project names from Concordia") {
    const auto& expected = golden().at("codes");
    for (const auto& test : expected.at("fetched")) {
        ProjectCodesOptions options;
        if (test.contains("missing"))
            options.env.emplace();
        else
            options.url = "http://roster.invalid/";
        options.fetch_impl = [&](std::string_view url,
                                 double timeout_ms) -> Expected<RosterResponse, RosterFailure> {
            LAPILLI_CHECK_EQ(url, "http://roster.invalid/");
            LAPILLI_CHECK_EQ(timeout_ms, 1500.0);
            if (test.contains("failure"))
                return Unexpected{RosterFailure{test.at("failure").get<std::string>()}};
            return RosterResponse{test.at("status").get<int>(), test.at("body").get<std::string>()};
        };
        LAPILLI_CHECK_EQ(text_of(row(take(fetch_project_codes(options)))),
                         text_of(test.at("roster")));
    }
    for (const auto& test : expected.at("environments")) {
        ProjectCodesOptions options;
        options.env.emplace();
        for (const auto& [name, value] : test.at("env").items())
            options.env->set(name, value.get<std::string>());
        LAPILLI_CHECK_EQ(text_of(nullable(take(resolve_project_codes_url(options)))),
                         text_of(test.at("url")));
    }
    for (const auto& test : expected.at("urls")) {
        ProjectCodesOptions options;
        options.env.emplace();
        options.url = test.at("given").get<std::string>();
        LAPILLI_CHECK_EQ(text_of(nullable(take(resolve_project_codes_url(options)))),
                         text_of(test.at("url")));
    }
}

LAPILLI_TEST("Reuse of a map until its sources change") {
    clear_domain_map_memo();
    const TestTree tree;
    tree.write("spec/feature/a.md", "# 甲\n");
    MapProjectSource source;
    source.id = "self";
    source.root_path = tree.root();
    double clock = 0;
    int built = 0;
    LoadBundleOptions options;
    options.roster = ProjectRoster{};
    options.now_ms = [&] { return clock; };
    options.now = [&] { return std::to_string(++built); };
    const auto name = [&] {
        return take(load_project_domain_map(source, options)).records.at(0).name;
    };
    LAPILLI_CHECK_EQ(name(), "甲");
    tree.write("spec/feature/a.md", "# 乙\n");
    LAPILLI_CHECK_EQ(name(), "甲");
    clock = 30001;
    LAPILLI_CHECK_EQ(name(), "乙");
    LAPILLI_CHECK_EQ(built, 2);
    clock = 60003;
    LAPILLI_CHECK_EQ(name(), "乙");
    LAPILLI_CHECK_EQ(built, 2);
    options.refresh = true;
    LAPILLI_CHECK_EQ(name(), "乙");
    LAPILLI_CHECK_EQ(built, 3);
    clear_domain_map_memo();
}
} // namespace
} // namespace anatomia::map
