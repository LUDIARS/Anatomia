#include "knowledge/application/entrypoint_application.hpp"

#include "core/analyze.hpp"
#include "entrypoints/coloring.hpp"
#include "entrypoints/derive.hpp"
#include "entrypoints/detect.hpp"
#include "knowledge/entrypoint/derive.hpp"
#include "knowledge/entrypoint/project_reader.hpp"
#include "knowledge/persistence.hpp"
#include "project/types.hpp"

namespace anatomia::knowledge {
EntryPointKnowledgeApplication::EntryPointKnowledgeApplication(KnowledgeProjectPort port,
                                                               DomainKnowledgeApplication domains)
    : port_(std::move(port)), domains_(std::move(domains)) {}
KnowledgeResult<EntryPointInspection> EntryPointKnowledgeApplication::query() const {
    return read_project_entry_point_inspection(*port_.project);
}
KnowledgeResult<EntryPointSyncResult> EntryPointKnowledgeApplication::sync() {
    const auto& project = *port_.project;
    const auto paths = entry_point_knowledge_paths(project);
    if (!paths) return Unexpected{paths.error()};
    const auto state = domains_.state();
    if (!state) return Unexpected{state.error()};
    const auto loaded = port_.context();
    if (!loaded) return Unexpected{loaded.error()};
    if (!*loaded) return detail::knowledge_failure(KnowledgeError::Analysis, "no analysis context");
    const auto& ctx = **loaded;
    const auto revision = compute_entry_point_source_revision(project);
    if (!revision) return Unexpected{revision.error()};
    const auto manifest = entrypoints::detect_entry_points(ctx);
    if (!manifest)
        return detail::knowledge_failure(KnowledgeError::Analysis, manifest.error().message);
    const auto coloring = entrypoints::build_coloring(ctx, &*state);
    auto derived =
        entrypoints::derive_entry_point_graph({project.id, *revision, ctx, *manifest, &coloring});
    if (!derived)
        return detail::knowledge_failure(KnowledgeError::Analysis, derived.error().message);
    lapilli::OrderedSet<std::string> known;
    for (const auto& [id, node] : state->nodes)
        if (node.kind == KnowledgeNodeKind::Domain) known.add(id);
    auto graph = std::make_shared<entrypoints::EntryPointGraph>(std::move(*derived));
    auto canonical = materialize_entry_point_graph(
        {std::move(graph), project.root_path, ctx.functions, std::move(known)});
    if (!canonical) return Unexpected{canonical.error()};
    return sync_canonical_entry_points(
        {std::move(*canonical), paths->knowledge_log_path, paths->generated_root, state->head,
         [&project] { return compute_entry_point_source_revision(project); }});
}
} // namespace anatomia::knowledge
