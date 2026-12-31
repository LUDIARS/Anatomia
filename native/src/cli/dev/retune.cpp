#include "cli/dev/dev.hpp"
#include "cli/dev/sample.hpp"
#include "common/js/object.hpp"
#include "core/analyze.hpp"
#include "domains/core/error.hpp"
#include "domains/retune/json_diagnostic.hpp"
#include "domains/retune/pipeline.hpp"
#include "providers/index.hpp"
#include "review/domain_review.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/js_math.hpp>

#include <chrono>
#include <cstdlib>
#include <iostream>

namespace anatomia::cli::dev {
namespace {
using lapilli::Json;
namespace retune = domains::retune;

std::string setting(const char* name) {
    const auto* value = std::getenv(name);
    return value ? value : "";
}
void log(std::string_view line) { std::cerr << line << '\n'; }

// Date#toISOString of the current time.
std::string timestamp() {
    using namespace std::chrono;
    const auto now = floor<milliseconds>(system_clock::now());
    const auto day = floor<days>(now);
    const year_month_day date{day};
    const hh_mm_ss time{now - day};
    const auto pad = [](auto value, std::size_t width) {
        auto text = std::to_string(value);
        return std::string(width - std::min(width, text.size()), '0') + text;
    };
    return pad(static_cast<int>(date.year()), 4) + "-" +
           pad(static_cast<unsigned>(date.month()), 2) + "-" +
           pad(static_cast<unsigned>(date.day()), 2) + "T" + pad(time.hours().count(), 2) + ":" +
           pad(time.minutes().count(), 2) + ":" + pad(time.seconds().count(), 2) + "." +
           pad(time.subseconds().count(), 3) + "Z";
}

// The split and merge steps read only this part of the review.
retune::DomainReviewSummary findings_of(const review::DomainReviewReport& report) {
    retune::DomainReviewSummary summary;
    for (const auto& row : report.domains)
        summary.domains.push_back(
            {row.domain, row.internal_edges, row.boundary_edges, row.cohesion});
    for (const auto& row : report.boundary_drift) {
        auto& finding = summary.boundary_drift.emplace_back();
        finding.name = row.name;
        finding.file = row.file;
        finding.line = row.line;
        finding.domain = row.domain;
        finding.suggested = row.suggested;
        for (const auto& vote : row.votes) finding.votes.push_back({vote.domain, vote.count});
    }
    for (const auto& row : report.overlap)
        summary.overlap.push_back({row.name, row.file, row.line, row.domains});
    return summary;
}

retune::LLMClient adapt(const providers::LLMClient& llm) {
    return [llm](std::string_view prompt) -> Expected<std::string, domains::DomainDiagnostic> {
        auto answer = llm(prompt);
        if (!answer)
            return Unexpected{domains::DomainDiagnostic{domains::DomainError::CompletionFailed,
                                                        answer.error().message}};
        return std::move(*answer);
    };
}

[[noreturn]] void reject(std::string message) { throw Failure{std::move(message)}; }

// snapshot.projects.find(p => p.id === snapshot.selected) ?? snapshot.projects[0]
Json* selected_project(Json& snapshot) {
    if (snapshot.is_null())
        reject("TypeError: Cannot read properties of null (reading 'projects')");
    if (!snapshot.is_object() || !snapshot.contains("projects")) return nullptr;
    auto& projects = snapshot.at("projects");
    if (projects.is_null()) return nullptr;
    if (!projects.is_array()) reject("TypeError: snap.projects?.find is not a function");
    const auto field = [](const Json& owner, const char* key) -> std::optional<Json> {
        if (!owner.is_object() || !owner.contains(key)) return std::nullopt;
        return owner.at(key);
    };
    const auto wanted = field(snapshot, "selected");
    for (auto& project : projects) {
        if (project.is_null()) reject("TypeError: Cannot read properties of null (reading 'id')");
        const auto id = field(project, "id");
        // Two objects or arrays are never the same value.
        if (id == wanted && !(id && id->is_structured())) return &project;
    }
    return projects.empty() ? nullptr : &projects.front();
}

// Let the panel load the generated definitions: the registry of the repository names their folder.
void point_registry(const std::string& repo, const std::string& ontology_dir) {
    const auto file = path::join(path::join(repo, ".anatomia"), "projects.json");
    const auto text = read_source(file);
    if (!text) reject(text.error());
    Json snapshot;
    try {
        snapshot = lapilli::json::parse(*text);
    } catch (const lapilli::json::JsonError& error) {
        reject("SyntaxError: " + retune::detail::syntax_error(*text, error.what()));
    }
    js::order_keys(snapshot);
    auto* project = selected_project(snapshot);
    if (!project || !project->is_object()) return;
    (*project)["ontologyDir"] = ontology_dir;
    try {
        lapilli::fs::write_file(lapilli::fs::from_utf8(file),
                                lapilli::json::stringify(snapshot, 2) + "\n");
    } catch (const lapilli::fs::FsError& error) {
        reject(std::string{"Error: "} + error.what());
    }
    const auto id = project->contains("id") ? project->at("id") : Json("undefined");
    log("[retune] set ontologyDir on project \"" +
        (id.is_string() ? id.get<std::string>() : lapilli::json::stringify(id)) + "\" → " +
        ontology_dir);
}

void log_review(const review::DomainReviewReport::Summary& summary) {
    constexpr double kPercent = 100;
    log("[retune] domain review: " + std::to_string(summary.domains) + " domains, coverage " +
        lapilli::js_math::js_to_fixed(summary.coverage * kPercent, 1) + "%, boundaryDrift " +
        std::to_string(summary.boundary_drift) + ", overlap " + std::to_string(summary.overlap));
}

void log_report(const retune::RetuneReport& report) {
    for (const auto& step : report.steps) {
        log("  step " + std::to_string(step.step) + " [" + (step.llm ? "LLM " : "mech") + "] " +
            step.title + " — " + step.summary);
        if (!step.notes) continue;
        for (const auto& note : *step.notes) log("      · " + note);
    }
    std::size_t modules = 0;
    for (const auto& domain : report.taxonomy.domains) modules += domain.modules.size();
    const auto& unassigned = report.taxonomy.unassigned;
    log("[retune] iteration " + std::to_string(report.iteration) + " — " +
        std::to_string(report.taxonomy.domains.size()) + " domains, " + std::to_string(modules) +
        " modules, " + std::to_string(unassigned ? unassigned->count : 0) + " unassigned");
    if (report.human_review_notes.empty()) return;
    log("\n=== 人間判断 (step 7) ===");
    for (const auto& note : report.human_review_notes) log(note);
}

Json encode(const retune::RetuneReport& report) {
    auto rows = Json::array();
    for (const auto& domain : report.taxonomy.domains) {
        auto modules = Json::array();
        for (const auto& module : domain.modules)
            modules.push_back({{"name", module.name}, {"paths", module.paths}});
        rows.push_back({{"name", domain.name},
                        {"description", domain.description},
                        {"modules", std::move(modules)}});
    }
    Json result{{"project", report.project},
                {"iteration", report.iteration},
                {"haltForHuman", report.halt_for_human},
                {"written", report.written},
                {"domains", std::move(rows)}};
    if (const auto& unassigned = report.taxonomy.unassigned)
        result["unassigned"] = {{"count", unassigned->count}, {"sample", unassigned->sample}};
    return result;
}

Result run_pass() {
    auto repo = setting("RETUNE_REPO");
    if (repo.empty()) {
        auto current = path::resolve(".");
        if (!current) throw Failure{"Error: " + std::string{node_path::to_string(current.error())}};
        repo = std::move(*current);
    }
    auto project = setting("RETUNE_PROJECT");
    if (project.empty()) project = "anatomia";
    retune::RetuneOptions options;
    if (const auto large = setting("RETUNE_LARGE_PERCENTILE"); !large.empty())
        options.large_percentile = lapilli::js_math::js_to_number(large);
    const auto providers = unwrap(providers::resolve_providers());
    log("[retune] providers: " + providers.describe());
    log("[retune] repo=" + repo + " project=" + project);
    // Analyze once. The deterministic review of that context is evidence for the split and merge.
    const auto context = analyze_quietly(repo);
    const auto review = unwrap(review::build_domain_review(context));
    log_review(review.summary);
    options.now = timestamp();
    const auto findings = findings_of(review);
    const auto report = unwrap(
        retune::run_retune_on_context(context, project, adapt(providers.llm), options, &findings));
    try {
        point_registry(repo, report.ontology_dir);
    } catch (const Failure& failure) {
        log("[retune] projects.json ontologyDir update skipped: " + failure.message);
    }
    log_report(report);
    return Output{.output = lapilli::json::stringify(encode(report), 2)};
}
} // namespace

Result cmd_retune(Arguments) { return guarded(run_pass); }

} // namespace anatomia::cli::dev
