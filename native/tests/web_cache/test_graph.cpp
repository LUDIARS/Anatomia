#include "support.hpp"
#include "web/export/vis_data.hpp"
#include "web_cache/graph_split.hpp"
#include "web_cache/store.hpp"

#include <lapilli/text.hpp>

#include <cstdint>
#include <map>

namespace anatomia::tests::web_cache {
namespace {
using project::GraphViewMode;

web::VisNode node(const std::string& id, const std::string& group) {
    web::VisNode result;
    result.id = id;
    result.label = id;
    result.title = id + "\ntitle";
    result.group = group;
    result.color = {"#58a6ff", "#30363d", {"#ffffff", "#58a6ff"}};
    result.size = 10;
    result.font = {"#e1e4e8", 11};
    auto& meta = result.meta;
    meta.name = id;
    meta.kind = "function";
    meta.file = group + "/f.ts";
    meta.line = 1;
    meta.domain = "d";
    meta.coupling = 2;
    meta.cyclomatic = 1;
    meta.fan_in = 1;
    meta.fan_out = 1;
    meta.member_anchors = {id};
    meta.member_count = 1;
    return result;
}

web::VisEdge edge(const std::string& from, const std::string& to, std::size_t count,
                  const std::string& label = "calls") {
    web::VisEdge result{from, to, label, "to", {8, "#6e7681", 0}, {"#58a6ff", 0.5}, 1.5, {}, {}};
    if (count > 0) result.member_edge_count = count;
    return result;
}

void summarize(web::VisGraphView& view) {
    view.summary = {"demo", 3, view.nodes.size(),      view.nodes.size(), view.edges.size(),
                    2,      4, GraphViewMode::Function};
}

void expand(web::VisGraphView& view, const Json& input) {
    for (const auto& row : input.at("nodes"))
        view.nodes.push_back(node(row.at(0).get<std::string>(), row.at(1).get<std::string>()));
    for (const auto& row : input.at("edges"))
        view.edges.push_back(edge(row.at(0).get<std::string>(), row.at(1).get<std::string>(),
                                  row.size() > 2 ? row.at(2).get<std::size_t>() : 0,
                                  row.size() > 3 ? row.at(3).get<std::string>() : "calls"));
    summarize(view);
}

web::VisData vis(const Json& input) {
    web::VisData data;
    expand(data, input.at("function"));
    expand(data.views.class_view, input.at("class"));
    data.default_view =
        input.at("defaultView") == "class" ? GraphViewMode::Class : GraphViewMode::Function;
    return data;
}

// The generator of large() in 03-web-cache-graph.mjs.
class Random {
public:
    explicit Random(std::uint32_t seed) : state_(seed) {}
    [[nodiscard]] std::uint32_t next(std::uint32_t limit) {
        state_ ^= state_ << 13U;
        state_ ^= state_ >> 17U;
        state_ ^= state_ << 5U;
        return state_ % limit;
    }

private:
    std::uint32_t state_;
};

web::VisData large(const Json& size) {
    const auto nodes = size.at("nodes").get<std::uint32_t>();
    const auto groups = size.at("groups").get<std::uint32_t>();
    Random random{size.at("seed").get<std::uint32_t>()};
    web::VisData data;
    for (std::uint32_t i = 0; i < nodes; ++i)
        data.nodes.push_back(node("n" + std::to_string(i),
                                  "g" + std::to_string(i % 3 != 0 ? random.next(groups) : 0)));
    for (std::uint32_t i = 0; i < size.at("edges").get<std::uint32_t>(); ++i) {
        const auto from = random.next(nodes);
        const auto to = random.next(4) != 0 ? random.next(nodes) : 3 * random.next(300);
        const auto count = random.next(5);
        data.edges.push_back(edge("n" + std::to_string(from), "n" + std::to_string(to), count));
    }
    summarize(data);
    summarize(data.views.class_view);
    return data;
}

Json slices_json(const std::vector<web_cache::GraphSlice>& slices) {
    auto result = Json::object();
    for (const auto& slice : slices) result[slice.key] = web_cache::encode(slice);
    return result;
}

constexpr auto kSmall = "the overview and both slice modes match Node";
LAPILLI_TEST(kSmall) {
    const auto data = golden("graph.json");
    for (const auto& row : data.at("cases")) {
        const auto graph = vis(row.at("input"));
        LAPILLI_CHECK_EQ(lapilli::json::stringify(web_cache::build_graph_overview(graph)),
                         lapilli::json::stringify(row.at("overview")));
        const auto slices = web_cache::build_graph_slices(graph);
        LAPILLI_CHECK_EQ(lapilli::json::stringify(slices_json(slices.at(0))),
                         lapilli::json::stringify(row.at("slices").at("function")));
        LAPILLI_CHECK_EQ(lapilli::json::stringify(slices_json(slices.at(1))),
                         lapilli::json::stringify(row.at("slices").at("class")));
    }
}

constexpr auto kCapped = "every cap keeps the nodes and edges that Node keeps";
LAPILLI_TEST(kCapped) {
    const auto data = golden("graph.json");
    for (const auto& row : data.at("capped")) {
        const auto graph = large(row.at("size"));
        const auto overview = web_cache::build_graph_overview(graph);
        LAPILLI_CHECK_EQ(Json(overview.at("overview").at("edges").size()), row.at("kept"));
        LAPILLI_CHECK_EQ(overview.at("prunedEdgeCount"), row.at("pruned"));
        LAPILLI_CHECK_EQ(lapilli::crypto::sha256_hex(lapilli::json::stringify(overview)),
                         str(row, "overview"));
        const auto slices = web_cache::build_graph_slices(graph);
        const auto& expected = row.at("slices");
        for (std::size_t i = 0; i < expected.size(); ++i) {
            const auto& slice = slices.at(0).at(i);
            const auto digest =
                lapilli::crypto::sha256_hex(lapilli::json::stringify(web_cache::encode(slice)));
            LAPILLI_CHECK_EQ(
                Json::array({slice.key, slice.nodes.size(), slice.edges.size(),
                             slice.pruned_node_count, slice.pruned_edge_count, digest}),
                expected.at(i));
        }
    }
}

std::map<std::string, std::string> tree(const std::string& directory) {
    std::map<std::string, std::string> files;
    const auto root = lapilli::fs::from_utf8(directory);
    for (const auto& name : lapilli::fs::list_files_recursive(root))
        files[name] =
            lapilli::fs::read_file_or_throw(root / lapilli::fs::from_utf8(name), 1U << 24U);
    return files;
}

std::map<std::string, std::string> expected_tree(const Json& files) {
    std::map<std::string, std::string> result;
    for (const auto& [name, text] : files.items()) result[name] = text.get<std::string>();
    return result;
}

constexpr auto kStore = "prepared files hold the bytes of Node and drop earlier groups";
LAPILLI_TEST(kStore) {
    const auto data = golden("graph.json");
    const auto& store = data.at("store");
    const Scratch scratch;
    const auto cache = scratch.file("cache");
    const auto small = vis(data.at("cases").at(0).at("input"));
    const auto fan = vis(data.at("cases").at(1).at("input"));
    const std::string prepared = "2026-01-02T03:04:05.000Z";
    auto bundle = store.at("bundle");
    bundle["graph"] = {{"nodes", {1, 2}}};
    const auto before = web_cache::build_graph_slices(fan);
    const auto first =
        take(web_cache::write_web_cache(cache, {"demo", "old", prepared}, bundle, &before));
    LAPILLI_CHECK_EQ(lapilli::json::stringify(first.at("counts")),
                     lapilli::json::stringify(store.at("first")));
    bundle["graph"] = web_cache::build_graph_overview(small);
    const auto slices = web_cache::build_graph_slices(small);
    static_cast<void>(take(web_cache::write_web_cache(
        cache, {"demo", std::string(64, 'f'), prepared}, bundle, &slices)));
    LAPILLI_CHECK(tree(web_cache::web_dir(cache)) == expected_tree(store.at("files")));
    const auto sparse = scratch.file("sparse");
    static_cast<void>(take(web_cache::write_web_cache(
        sparse, {"demo", "f", prepared}, {{"domain-map", {{"records", Json::array()}}}})));
    LAPILLI_CHECK(tree(web_cache::web_dir(sparse)) == expected_tree(store.at("sparse")));
}

constexpr auto kRead = "damaged, foreign and absent files read as not prepared";
LAPILLI_TEST(kRead) {
    const auto data = golden("graph.json");
    const auto& store = data.at("store");
    const auto key = store.at("keys").at(2).at(0).get<std::string>().substr(0, 16);
    for (const auto& row : store.at("reads")) {
        const Scratch scratch;
        auto files = expected_tree(store.at("files"));
        if (row.contains("file")) {
            if (row.at("text").is_null())
                files.erase(str(row, "file"));
            else
                files[str(row, "file")] = str(row, "text");
        }
        for (const auto& [name, text] : files)
            lapilli::fs::write_file(lapilli::fs::from_utf8(scratch.file("web/" + name)), text);
        const auto cache = scratch.file("");
        const auto same = [](const std::optional<Json>& actual, const Json& expected) {
            LAPILLI_CHECK_EQ(lapilli::json::stringify(actual.value_or(Json(nullptr))),
                             lapilli::json::stringify(expected));
        };
        same(web_cache::read_web_manifest(cache), row.at("manifest"));
        same(web_cache::read_web_view(cache, "domains"), row.at("view"));
        LAPILLI_CHECK_EQ(web_cache::read_web_graph_slice(cache, GraphViewMode::Function,
                                                         lapilli::text::ascii_upper(key))
                             .has_value(),
                         row.at("slice").get<bool>());
        for (const auto& candidate : store.at("keys"))
            LAPILLI_CHECK(!web_cache::read_web_graph_slice(cache, GraphViewMode::Function,
                                                           candidate.at(0).get<std::string>()));
        LAPILLI_CHECK(!web_cache::read_web_view(cache, "../web/domains"));
    }
}
} // namespace
} // namespace anatomia::tests::web_cache
