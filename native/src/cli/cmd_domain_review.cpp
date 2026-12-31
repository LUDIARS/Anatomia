// @spec feature: 決定的ドメイン taxonomy レビュー
#include "cli/common_args.hpp"
#include "core/analyze.hpp"
#include "domains/program/config.hpp"
#include "entrypoints/detect.hpp"
#include "knowledge/domain/ux_critical.hpp"
#include "project/manager.hpp"
#include "project/paths.hpp"
#include "review/business_domains.hpp"
#include "review/domain_review_by_layer.hpp"
#include "review/domain_review_format.hpp"
#include "review/json.hpp"
#include "screens/detect.hpp"
#include "supply/plan/ux_critical_bridge.hpp"

#include <lapilli/fs.hpp>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <system_error>
#include <utility>

namespace anatomia::cli {
namespace {
// The analysis and what the registry knows about its project.
struct Subject {
    std::shared_ptr<const core::AnalysisContext> context;
    std::string root;
    std::string project_id;
    std::optional<std::string> knowledge_write_root;
    std::optional<std::string> domains_dir;
};

Unexpected<Error> failed(std::string message) { return Unexpected{Error{std::move(message)}}; }

bool is_directory(const std::string& path) {
    std::error_code error;
    return std::filesystem::is_directory(lapilli::fs::from_utf8(path), error);
}

Expected<Subject, Error> registered(const std::string& name) {
    auto manager = project::ProjectManager::load();
    if (!manager) return failed(manager.error().message);
    const auto id = manager->resolve_id(name);
    if (!id) return failed(id.error().message);
    auto context = manager->get_context(*id);
    if (!context) return failed(context.error().message);
    const auto project = manager->get(*id);
    if (!project) return failed("no such project: " + *id);
    // The analysis has already warned about a directory that is gone.
    const bool configured = project->ontology_dir && is_directory(*project->ontology_dir);
    return Subject{
        .context = std::move(*context),
        .root = project->root_path,
        .project_id = *id,
        .knowledge_write_root = project->knowledge_write_root,
        .domains_dir = configured ? project->ontology_dir : review::operator_domains_dir()};
}

Expected<Subject, Error> subject_of(const CommonArgs& args) {
    if (args.project && !args.project->empty()) return registered(*args.project);
    auto context = core::analyze(args.repo);
    if (!context) return failed(context.error().message);
    return Subject{.context = std::make_shared<const core::AnalysisContext>(std::move(*context)),
                   .root = args.repo,
                   .project_id = project::path::basename(args.repo),
                   .knowledge_write_root = std::nullopt,
                   .domains_dir = review::operator_domains_dir()};
}

// Approved ownership of code that a screen enters makes a domain critical.
Expected<std::vector<std::string>, Error> ux_critical(const Subject& subject) {
    const auto& ctx = *subject.context;
    const auto known =
        supply::has_knowledge_log(ctx.repo_path, subject.project_id, subject.knowledge_write_root);
    if (!known) return failed(known.error().message);
    if (!*known) return std::vector<std::string>{};
    const auto screens = screens::detect_screens(ctx);
    if (!screens) return failed(std::string{screens::to_string(screens.error())});
    const auto entries =
        entrypoints::detect_entry_points(ctx, {.screens = &*screens, .config = nullptr});
    if (!entries) return failed(entries.error().message);
    knowledge::UxCriticalSurface surface;
    for (const auto& entry : entries->entries)
        if (std::ranges::contains(entry.classes, entrypoints::EntryClass::Screen))
            surface.entry_code_symbol_ids.push_back(entry.id);
    for (const auto& screen : screens->screens) surface.screen_files.push_back(screen.file);
    supply::UxCriticalBridgeInput input{.repo_path = ctx.repo_path,
                                        .project_id = subject.project_id,
                                        .knowledge_write_root = subject.knowledge_write_root,
                                        .detections = {},
                                        .surface = &surface};
    if (ctx.domains)
        for (const auto& domain : *ctx.domains) {
            auto& row = input.detections.emplace_back();
            row.domain = domain.domain;
            for (const auto& anchor : domain.implementors) row.implementors.push_back(anchor.value);
        }
    auto names = supply::resolve_ux_critical_domain_names(input);
    if (!names) return failed(names.error().message);
    return std::move(*names);
}

Result run(const CommonArgs& args) {
    const auto subject = subject_of(args);
    if (!subject) return Unexpected{subject.error()};
    const auto& ctx = *subject->context;
    const auto definitions = review::load_business_domains(subject->root, subject->domains_dir);
    if (!definitions) return failed(definitions.error().message);
    auto critical = ux_critical(*subject);
    if (!critical) return Unexpected{critical.error()};
    review::DomainReviewOptions options;
    options.ux_critical_domains = std::move(*critical);
    auto& specs = options.domain_defs.emplace();
    for (const auto& item : *definitions) specs.push_back({item.definition->name, item.spec_refs});
    const auto report = review::build_domain_review(ctx, options);
    if (!report) return failed(report.error().message);
    if (!args.by_layer) {
        if (args.json) return json_output(review::to_json(*report));
        return Output{review::format_domain_review(*report)};
    }
    // The layers are a second view. They never change the exit code.
    const auto config = domains::load_program_domain_config(ctx.repo_path);
    if (!config) return failed(config.error().message);
    const auto layers = review::build_domain_review_by_layer(ctx, *report, *config);
    if (!layers) return failed(layers.error().message);
    if (args.json) {
        auto json = review::to_json(*report);
        json["byLayer"] = review::to_json(*layers);
        return json_output(json);
    }
    return Output{review::format_domain_review(*report) + "\n" +
                  review::format_domain_review_by_layer(*layers)};
}
} // namespace

Result cmd_domain_review(Arguments argv) {
    const auto args = parse_common("domain-review", argv);
    if (!args) return Unexpected{args.error()};
    return observed("domain-review", {}, args->repo, args->project, [&] { return run(*args); });
}

} // namespace anatomia::cli
