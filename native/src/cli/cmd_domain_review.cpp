// @spec feature: 決定的ドメイン taxonomy レビュー
#include "cli/common_args.hpp"
#include "cli/node_files.hpp"
#include "core/analyze.hpp"
#include "domains/program/config.hpp"
#include "entrypoints/detect.hpp"
#include "knowledge/domain/ux_critical.hpp"
#include "project/manager.hpp"
#include "project/map_sources.hpp"
#include "project/paths.hpp"
#include "review/business_domains.hpp"
#include "review/domain_review_by_layer.hpp"
#include "review/domain_review_format.hpp"
#include "review/json.hpp"
#include "screens/detect.hpp"
#include "supply/plan/ux_critical_bridge.hpp"

#include <lapilli/text.hpp>

#include <algorithm>
#include <memory>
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

// Match the string rendering in Node's inspected filesystem error.
std::u16string quote_path_segment(std::u16string_view path) {
    char16_t quote = u'\'';
    if (path.contains(u'\'')) {
        if (!path.contains(u'"'))
            quote = u'"';
        else if (!path.contains(u'`') && !path.contains(u"${"))
            quote = u'`';
    }

    constexpr std::u16string_view hex = u"0123456789ABCDEF";
    constexpr char16_t short_escapes[] = u"btn\0fr";
    std::u16string quoted(1, quote);
    for (const auto point : path) {
        if (point == quote || point == u'\\') {
            quoted += u'\\';
            quoted += point;
        } else if (point >= u'\b' && point <= u'\r' && point != u'\v') {
            quoted += u'\\';
            quoted += short_escapes[point - u'\b'];
        } else if (point < u' ' || (point >= u'\x7f' && point <= u'\x9f')) {
            quoted += u"\\x";
            quoted += hex[point >> 4];
            quoted += hex[point & 0xf];
        } else {
            quoted += point;
        }
    }
    quoted += quote;
    return quoted;
}

std::string inspect_path(std::string_view path) {
    const auto utf16 = lapilli::text::to_utf16(path);
    // Node uses an 80-column break length, with six columns reserved for object indentation.
    constexpr std::size_t multiline_threshold = 74;
    std::u16string_view remaining{utf16};
    std::u16string quoted;
    if (remaining.size() > multiline_threshold) {
        for (auto newline = remaining.find(u'\n'); newline < remaining.size() - 1;
             newline = remaining.find(u'\n')) {
            quoted += quote_path_segment(remaining.substr(0, newline + 1));
            quoted += u" +\n    ";
            remaining.remove_prefix(newline + 1);
        }
    }
    quoted += quote_path_segment(remaining);
    return lapilli::text::to_utf8(quoted);
}

// The ontology resolver mirrors Node's lstat message for the first missing component.
Unexpected<Error> definition_failure(std::string message) {
    constexpr std::string_view prefix = "ENOENT: no such file or directory, lstat '";
    if (!message.starts_with(prefix) || !message.ends_with('\'')) return failed(std::move(message));

    const auto path =
        std::string_view(message).substr(prefix.size(), message.size() - prefix.size() - 1);
    const auto quoted = inspect_path(path);
#ifdef _WIN32
    constexpr auto errno_value = "-4058"; // UV_ENOENT
#else
    constexpr auto errno_value = "-2"; // -ENOENT
#endif
    message += std::string("\n  errno: ") + errno_value +
               ",\n  code: 'ENOENT',\n  syscall: 'lstat',\n  path: " + quoted + "\n}";
    return failed(std::move(message));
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
    auto domains = project::effective_ontology_dir(*project);
    if (!domains) domains = review::operator_domains_dir();
    return Subject{.context = std::move(*context),
                   .root = project->root_path,
                   .project_id = *id,
                   .knowledge_write_root = project->knowledge_write_root,
                   .domains_dir = std::move(domains)};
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
    if (!definitions) return definition_failure(definitions.error().message);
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
    return observed("domain-review", {}, args->repo, args->project,
                    [&] { return crash_on_error(run(*args)); });
}

} // namespace anatomia::cli
