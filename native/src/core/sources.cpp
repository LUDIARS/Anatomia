// @spec 言語判定
// @spec 決定性 / 耐障害性
#include "cache/transcript.hpp"
#include "core/analysis_phases.hpp"
#include "dag/extract.hpp"
#include "dag/merkle.hpp"
#include "dag/normalize.hpp"
#include "fs/repo_path.hpp"
#include "fs/source_extensions.hpp"
#include "graph/reference_syntax.hpp"
#include "obs/vestigium.hpp"
#include "project/file_cache.hpp"
#include "project/paths.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <chrono>
#include <iostream>

namespace anatomia::core::detail {
namespace {
bool excluded_script(const std::string& path) {
    const auto name = lapilli::text::ascii_lower(project::path::basename(path));
    if (name.ends_with(".d.ts") || name.ends_with(".d.mts") || name.ends_with(".d.cts"))
        return true;
    const auto parts = "/" + project::slashes(path) + "/";
    return parts.contains("/node_modules/") || parts.contains("/dist/") || parts.contains("/.git/");
}

bool selected(const AnalysisContext& context, const std::string& path) {
    const auto ext = project::extension(path);
    if (!fs::analyzed_source_exts().has(ext)) return false;
    if (fs::ts_family_exts().has(ext) && excluded_script(path)) return false;
    if (!context.partial || !context.partial->paths) return true;
    const auto relative = fs::to_repo_relative(path, context.repo_path);
    return std::ranges::any_of(*context.partial->paths, [&](const auto& item) {
        auto prefix = project::slashes(item);
        while (prefix.ends_with('/')) prefix.pop_back();
        return relative == prefix || relative.starts_with(prefix + "/");
    });
}

// Manage the lifetime of template matchers independently of each file's tree.
struct Templates {
    std::vector<domains::TemplateRule> active;
    lapilli::OrderedSet<std::string> keys;
    std::optional<std::vector<domains::PreparedTemplateMatcher>> prepared;
    std::optional<domains::DomainDiagnostic> failure;

    explicit Templates(const domains::DomainOntology* ontology) {
        if (!ontology) return;
        for (const auto& [name, def] : ontology->domains) {
            for (const auto& rule : def.template_rules) {
                const auto key = domains::template_match_key(rule);
                if (keys.has(key)) continue;
                keys.add(key);
                active.push_back(rule);
            }
        }
    }
    bool covers(const FileNode& file) const {
        if (failure || keys.empty()) return true;
        return std::ranges::all_of(file.functions, [&](const auto& fn) {
            if (fn.body_ast) return true;
            if (!file.template_keys || !fn.template_matches) return false;
            return std::ranges::all_of(keys, [&](const auto& key) {
                return std::ranges::find(*file.template_keys, key) != file.template_keys->end() &&
                       fn.template_matches->has(key);
            });
        });
    }
    void record(FileNode& file) {
        if (active.empty() || failure || file.functions.empty()) return;
        if (!prepared) {
            auto result = domains::prepare_template_matchers(active);
            if (!result) {
                failure = result.error();
                return;
            }
            prepared = std::move(*result);
        }
        domains::record_template_matches(*prepared, file.functions);
        if (!file.template_keys) file.template_keys.emplace();
        for (const auto& key : keys) {
            if (std::ranges::find(*file.template_keys, key) == file.template_keys->end())
                file.template_keys->push_back(key);
        }
    }
    void release(FileNode& file) {
        for (auto& fn : file.functions) {
            if (!std::holds_alternative<std::monostate>(fn.edge_info)) continue;
            auto info = graph::extract_function_edge_info(fn);
            if (info)
                fn.edge_info = std::move(*info);
            else
                fn.edge_info = nullptr;
        }
        record(file);
        for (auto& fn : file.functions) fn.body_ast.reset();
    }
};

Expected<FileNode, dag::DagDiagnostic> parse_file(std::string_view root, const std::string& path,
                                                  std::string_view source) {
    const auto lang = lang_for(path);
    auto tree = dag::parse(lapilli::text::to_utf16(source), lang);
    if (!tree) return Unexpected{tree.error()};
    auto functions = dag::extract_functions(*tree, path);
    auto types = dag::extract_type_decls(*tree, path);
    const auto relative = fs::to_repo_relative(path, root);
    for (auto& fn : functions) {
        if (!fn.body_ast)
            return Unexpected{dag::DagDiagnostic{dag::DagError::MissingBody, fn.name}};
        const auto anchor = dag::assign_anchor_id(fn, dag::normalize(*fn.body_ast), relative);
        if (!anchor) return Unexpected{anchor.error()};
    }
    auto file = dag::build_file_node(path, std::move(functions), std::move(types));
    if (!file) return Unexpected{file.error()};
    file->reference_syntax = lang == Lang::TypeScript || lang == Lang::Tsx
                                 ? graph::extract_reference_syntax(*tree, file->functions)
                                 : SourceReferenceSyntax{};
    return file;
}

bool reusable(const FileNode& file, std::string_view hash, bool retain,
              const Templates& templates) {
    if (file.content_hash != hash || !file.reference_syntax) return false;
    if (!retain && !templates.covers(file)) return false;
    return std::ranges::all_of(file.functions, [retain](const auto& fn) {
        return fn.body_ast || (!retain && !std::holds_alternative<std::monostate>(fn.edge_info));
    });
}

std::optional<FileNode> lookup(const AnalyzeOptions& options, const std::string& path,
                               std::string_view hash, Templates& templates) {
    if (options.prior_files) {
        const auto* prior = options.prior_files->get(path);
        if (prior && reusable(*prior, hash, options.retain_ast, templates)) {
            auto file = *prior;
            if (!options.retain_ast) templates.release(file);
            return file;
        }
    }
    if (!options.retain_ast && options.file_cache) {
        auto file = options.file_cache->get(path, hash);
        if (file && reusable(*file, hash, false, templates)) return file;
    }
    return std::nullopt;
}

void skip(AnalysisContext& context, bool quiet, const std::string& path,
          const std::string& reason) {
    context.skipped->push_back({path, reason});
    obs::vg_write("warn", "anatomia analyze skipped file",
                  {{"repo", project::path::basename(context.repo_path)},
                   {"file", fs::to_repo_relative(path, context.repo_path)},
                   {"reason", lapilli::text::js_slice(reason, 0, 500)}});
    if (!quiet) std::cerr << "[anatomia/analyze] skipping " << path << ": " << reason << '\n';
}

// String(error) in the Node version: the class name, then the message.
std::string error_text(const dag::DagDiagnostic& error) {
    const bool deep = error.code == dag::DagError::SyntaxTooDeep;
    return (deep ? "SyntaxTooDeepError: " : "Error: ") + error.message;
}

void record_hit(const AnalyzeOptions& options, bool hit, std::string_view hash) {
    if (!options.transcript) return;
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    options.transcript->record(
        {{"kind", "get"},
         {"ts", std::chrono::duration_cast<std::chrono::milliseconds>(now).count()},
         {"session", options.session.value_or("")},
         {"ns", "perfile"},
         {"hit", hit},
         {"key", hash}});
}
} // namespace

Expected<std::monostate, AnalysisError> collect_sources(
    AnalysisContext& context, const AnalyzeOptions& options,
    std::span<const std::string> discovered, const domains::DomainOntology* ontology,
    std::optional<domains::DomainDiagnostic>& domain_failure) {
    Templates templates{ontology};
    for (const auto& path : discovered) {
        if (!selected(context, path)) continue;
        auto data = lapilli::fs::read_file(lapilli::fs::from_utf8(path), 0x1fffffe8);
        if (data.status != lapilli::fs::ReadStatus::ok) {
            skip(context, options.quiet, path, "read failed (" + data.error + ")");
            continue;
        }
        const auto source = lapilli::text::sanitize_utf8(data.bytes);
        const auto hash = dag::sha256_hex(source);
        if (!hash) return Unexpected{AnalysisError{"SHA-256 failed for " + path}};
        auto file = lookup(options, path, *hash, templates);
        record_hit(options, file.has_value(), *hash);
        if (!file) {
            auto parsed = parse_file(context.repo_path, path, source);
            if (!parsed) {
                skip(context, options.quiet, path,
                     "parse/extract failed (" + error_text(parsed.error()) + ")");
                continue;
            }
            file = std::move(*parsed);
            file->content_hash = *hash;
            if (!options.retain_ast) {
                templates.release(*file);
                if (options.file_cache) {
                    const auto stored = options.file_cache->set(path, *hash, *file);
                    if (!stored) obs::vg_write("debug", "anatomia per-file cache write failed");
                }
            }
        }
        context.functions.insert(context.functions.end(), file->functions.begin(),
                                 file->functions.end());
        context.files.push_back(std::move(*file));
    }
    if (templates.failure) domain_failure = std::move(templates.failure);
    return std::monostate{};
}
} // namespace anatomia::core::detail
