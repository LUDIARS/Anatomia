#include "web_cache/module_access.hpp"

#include "common/json_records.hpp"
#include "graph/query.hpp"

#include <lapilli/ordered.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <utility>

namespace anatomia::web_cache {
namespace {
// Edges from one module to another, by kind in the order of discovery.
struct Bucket {
    std::string target;
    std::size_t count = 0;
    lapilli::OrderedMap<EdgeKind, std::size_t> kinds;
};
using Buckets = lapilli::OrderedMap<std::string, Bucket>;

Json encode_bucket(const Bucket& bucket, const ModuleMeta& meta) {
    auto kinds = Json::object();
    for (const auto& [kind, count] : bucket.kinds) kinds[records::name(kind)] = count;
    return {{"targetModuleId", bucket.target},
            {"targetLabel", meta.label_of(bucket.target)},
            {"targetDomains", meta.domains_of(bucket.target)},
            {"count", bucket.count},
            {"kinds", std::move(kinds)}};
}
} // namespace

std::unordered_map<std::string, Json> compute_module_accesses(const graph::CodeGraphQuery& graph,
                                                              const modules::ModuleIndex& index,
                                                              const ModuleMeta& meta) {
    std::unordered_map<std::string, Buckets> by_source;
    const auto& data = graph.raw();
    for (const auto& [id, node] : data.nodes) {
        const auto* source = index.get(id);
        const auto* edges = data.adjacency.get(id);
        if (source == nullptr || edges == nullptr) continue;
        for (const auto& edge : *edges) {
            const auto* target = index.get(edge.to);
            if (target == nullptr || *target == *source) continue;
            auto& buckets = by_source[*source];
            if (!buckets.has(*target)) buckets.set(*target, {*target, 0, {}});
            auto& bucket = *buckets.get(*target);
            ++bucket.count;
            const auto* known = std::as_const(bucket.kinds).get(edge.kind);
            bucket.kinds.set(edge.kind, (known != nullptr ? *known : 0) + 1);
        }
    }
    std::unordered_map<std::string, Json> result;
    for (auto& [source, buckets] : by_source) {
        std::vector<Bucket> list;
        for (auto& [target, bucket] : buckets) list.push_back(std::move(bucket));
        std::ranges::stable_sort(list, [](const Bucket& a, const Bucket& b) {
            if (a.count != b.count) return a.count > b.count;
            return lapilli::text::js_compare(a.target, b.target) < 0;
        });
        auto rows = Json::array();
        for (const auto& bucket : list) rows.push_back(encode_bucket(bucket, meta));
        result.emplace(source, std::move(rows));
    }
    return result;
}

} // namespace anatomia::web_cache
