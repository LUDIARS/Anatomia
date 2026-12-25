// @spec 増分の仕組み（2 段）
#include "cache/embedding.hpp"
#include "core/analysis_phases.hpp"
#include "core/records.hpp"
#include "fs/walk.hpp"
#include "obs/vestigium.hpp"
#include "project/paths.hpp"
#include "spec/embed_cache.hpp"
#include "spec/explicit.hpp"
#include "spec/harden.hpp"
#include "spec/parse.hpp"
#include "spec/persist.hpp"
#include "spec/provider.hpp"
#include "spec/structural.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <iterator>

namespace anatomia::core::detail {
namespace {
std::vector<std::string> spec_files(const std::string& root, const AnalyzeOptions& options) {
    lapilli::OrderedSet<std::string> files;
    const auto collect = [&](const auto& dir) {
        for (const auto& path : fs::collect_project_files(dir, {".md"}, warn_walk)) files.add(path);
    };
    collect(root);
    if (options.spec_dirs)
        for (const auto& dir : *options.spec_dirs) collect(dir);
    return files.values();
}

Expected<std::string, AnalysisError> link_key(std::span<const std::string> paths,
                                              std::span<const FileNode> files,
                                              const AnalyzeOptions& options) {
    std::vector<spec::SpecFileContent> contents;
    for (const auto& path : paths) {
        auto data = lapilli::fs::read_file(lapilli::fs::from_utf8(path), 0x1fffffe8);
        if (data.status != lapilli::fs::ReadStatus::ok)
            return Unexpected{AnalysisError{data.error}};
        contents.push_back({path, lapilli::text::sanitize_utf8(data.bytes)});
    }
    std::optional<std::string_view> model;
    if (options.providers) model = options.providers->embed_model_id;
    auto key = spec::spec_link_cache_key(contents, files, model, options.knowledge_write_root);
    if (!key) return Unexpected{AnalysisError{std::string{spec::to_string(key.error())}}};
    return std::move(*key);
}

knowledge::OkfParserOptions parser_settings(std::string_view root, const AnalyzeOptions& options) {
    knowledge::OkfParserOptions settings;
    settings.project_id = project::path::basename(root);
    if (options.knowledge_write_root && !options.knowledge_write_root->empty()) {
        const auto data = project::path::join(*options.knowledge_write_root, "data");
        settings.generated_root = project::path::join(data, "generated/anatomia");
        settings.domain_root = project::path::join(data, "domains");
        settings.annotation_root = project::path::join(data, "scene-annotations");
    }
    return settings;
}

Expected<spec::SpecLinkResult, AnalysisError> proposals(const AnalysisContext& context,
                                                        const AnalyzeOptions& options,
                                                        std::span<const std::string> paths,
                                                        const spec::EmbeddingClient& embed) {
    auto* store = options.spec_link_cache.get();
    std::string key;
    if (store) {
        auto identity = link_key(paths, context.files, options);
        if (!identity) return Unexpected{identity.error()};
        key = std::move(*identity);
        if (auto raw = store->get(key)) {
            if (auto hit = records::spec_links(*raw)) return std::move(*hit);
        }
    }
    auto clauses = spec::parse_spec_files(paths, parser_settings(context.repo_path, options));
    if (!clauses) return Unexpected{AnalysisError{clauses.error().message}};
    std::vector<std::string> sources;
    for (const auto& file : context.files) sources.push_back(file.path);
    auto links = spec::find_explicit_links(*clauses, sources);
    if (!links) return Unexpected{AnalysisError{links.error().message}};
    auto structural = spec::find_structural_links(*clauses, sources);
    if (!structural) return Unexpected{AnalysisError{structural.error().message}};
    std::ranges::move(*structural, std::back_inserter(*links));
    if (embed) {
        auto semantic = spec::find_semantic_links(*clauses, sources, embed);
        if (!semantic) return Unexpected{AnalysisError{semantic.error().message}};
        std::ranges::move(*semantic, std::back_inserter(*links));
    }
    spec::SpecLinkResult result{std::move(*clauses), std::move(*links)};
    if (store) {
        const auto saved = store->set(key, records::encode(result));
        if (!saved) return Unexpected{AnalysisError{saved.error()}};
    }
    return result;
}
} // namespace

Expected<std::monostate, AnalysisError> link_specs(AnalysisContext& context,
                                                   const AnalyzeOptions& options,
                                                   cache::EmbeddingContext& embeddings) {
    const auto paths = spec_files(context.repo_path, options);
    if (paths.empty()) return std::monostate{};
    spec::EmbeddingClient embed;
    if (const auto& provider = options.providers) {
        auto adapter = spec::adapt_embedding_client(provider->embed, [](const auto& failure) {
            obs::vg_write("error", "anatomia embedding failed",
                          {{"category", static_cast<int>(failure.code)}});
        });
        embed = spec::cached_embedding_client(
            std::move(adapter), embeddings.shared_embedding_cache(), provider->embed_model_id);
        context.semantic_linked = true;
    }
    auto result = proposals(context, options, paths, embed);
    if (!result) return Unexpected{result.error()};
    context.spec_clauses = std::move(result->spec_clauses);
    auto latest = spec::load_ratified_links(context.repo_path);
    if (!latest) return Unexpected{AnalysisError{latest.error().message}};
    std::ranges::move(result->links, std::back_inserter(*latest));
    context.links = spec::combine_evidence(*latest);
    return std::monostate{};
}
} // namespace anatomia::core::detail
