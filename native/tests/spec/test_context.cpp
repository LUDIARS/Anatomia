#include "context/load_context.hpp"
#include "domains/core/detect.hpp"
#include "spec/explicit.hpp"
#include "spec/harden.hpp"
#include "spec/parse.hpp"
#include "spec/structural.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <filesystem>
namespace {
namespace dom = anatomia::domains;
namespace spec = anatomia::spec;
using anatomia::SpecClause;
void same_clause(const SpecClause& actual, const SpecClause& expected) {
    LAPILLI_CHECK_EQ(actual.id, expected.id);
    LAPILLI_CHECK(actual.document_id == expected.document_id &&
                  actual.explicit_id == expected.explicit_id);
    LAPILLI_CHECK_EQ(actual.source_file, expected.source_file);
    LAPILLI_CHECK_EQ(actual.heading, expected.heading);
    LAPILLI_CHECK_EQ(actual.text, expected.text);
    LAPILLI_CHECK(actual.unit_kind == expected.unit_kind &&
                  actual.structural_address == expected.structural_address);
    LAPILLI_CHECK_EQ(actual.source_lines.value().start, expected.source_lines.value().start);
    LAPILLI_CHECK_EQ(actual.source_lines.value().end, expected.source_lines.value().end);
    LAPILLI_CHECK(actual.revision_hash == expected.revision_hash &&
                  actual.modality == expected.modality);
    LAPILLI_CHECK(actual.domain_refs == expected.domain_refs &&
                  actual.symbol_refs == expected.symbol_refs);
    LAPILLI_CHECK(actual.code_references == expected.code_references &&
                  actual.embedding == expected.embedding);
    LAPILLI_CHECK_EQ(actual.provenance.value().source_revision,
                     expected.provenance.value().source_revision);
}
void same_domain(const dom::DetectionResult& actual, const dom::DetectionResult& expected) {
    LAPILLI_CHECK_EQ(actual.domain, expected.domain);
    LAPILLI_CHECK(actual.description == expected.description && actual.role == expected.role);
    LAPILLI_CHECK(actual.implementors == expected.implementors &&
                  actual.conforms == expected.conforms);
    LAPILLI_CHECK_EQ(actual.violations.size(), expected.violations.size());
    for (std::size_t i = 0; i < actual.violations.size(); ++i) {
        const auto& lhs = actual.violations[i];
        const auto& rhs = expected.violations[i];
        LAPILLI_CHECK(lhs.rule_id == rhs.rule_id && lhs.anchors == rhs.anchors);
        LAPILLI_CHECK(lhs.severity == rhs.severity);
        LAPILLI_CHECK_EQ(lhs.evidence, rhs.evidence);
    }
}
void materialize(const std::string& path) {
    lapilli::fs::write_file(
        path, lapilli::fs::read_file_or_throw("originals/" + path + ".fixture", 1000000));
}
// Materialize source bytes separately from the expected graph, links and clauses.
void run(const std::string& name) {
    const auto context = anatomia::tests::context::load_context(name + ".json");
    LAPILLI_CHECK(context && context->spec_clauses && context->domains && context->links);
    const auto& repo = context->repo_path;
    const auto path = repo + "/spec/feature/" + name + ".md";
    materialize(path);
    materialize(repo + "/spec/domains/" + name + ".domain.json");
    std::vector<std::string> files;
    for (const auto& file : context->files) {
        files.push_back(file.path);
        materialize(file.path);
    }
    anatomia::knowledge::OkfParserOptions options;
    options.project_id = name;
    const auto clauses = spec::parse_md_file(path, {}, options);
    LAPILLI_CHECK(clauses && clauses->size() == context->spec_clauses->size());
    for (std::size_t i = 0; i < clauses->size(); ++i)
        same_clause(clauses->at(i), context->spec_clauses->at(i));
    auto proposals = spec::find_explicit_links(*clauses, files);
    const auto structural = spec::find_structural_links(*clauses, files);
    LAPILLI_CHECK(proposals && structural);
    proposals->insert(proposals->end(), structural->begin(), structural->end());
    const auto links = spec::combine_evidence(*proposals);
    LAPILLI_CHECK_EQ(links.size(), context->links->size());
    for (std::size_t i = 0; i < links.size(); ++i) {
        const auto& expected = context->links->at(i);
        const auto& link = links[i];
        LAPILLI_CHECK(link.from == expected.from && link.to == expected.to);
        LAPILLI_CHECK(link.confidence == expected.confidence &&
                      link.evidence == expected.evidence && link.ratified == expected.ratified);
    }
    dom::LoadOntologyOptions settings;
    settings.builtins = dom::BuiltinMode::None;
    const auto ontology = dom::load_ontology(repo + "/spec/domains", settings);
    LAPILLI_CHECK(ontology);
    const auto detections =
        dom::detect_domains(*ontology, context->graph, context->functions, {repo});
    LAPILLI_CHECK(detections);
    const auto partition = dom::partition_detection_results(*detections);
    LAPILLI_CHECK_EQ(partition.domains.size(), context->domains->size());
    for (std::size_t i = 0; i < partition.domains.size(); ++i)
        same_domain(partition.domains[i], context->domains->at(i));
    LAPILLI_CHECK(context->policy_results &&
                  partition.policy_results.size() == context->policy_results->size());
}
constexpr auto kContext =
    "rebuild both Node contexts from all 42 originals and compare every clause, link, owner and "
    "violation";
LAPILLI_TEST(kContext) {
    run("market");
    run("recovery");
}
} // namespace
