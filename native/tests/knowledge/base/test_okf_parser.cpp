#include "knowledge/base/identity.hpp"
#include "knowledge/base/markdown_line.hpp"
#include "knowledge/base/okf_parser.hpp"
#include "knowledge/base/write_root.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/test/check.hpp>

#include <array>
#include <filesystem>
#include <type_traits>
namespace {
namespace kb = anatomia::knowledge;
using lapilli::Json;
static_assert(std::is_same_v<decltype(kb::parse_okf_content), kb::ParseOkfContent>);
static_assert(std::is_same_v<decltype(kb::parse_okf_file), kb::ParseOkfFile>);
Json clause_json(const anatomia::SpecClause& clause) {
    constexpr std::array<std::string_view, 6> kKinds{"heading",   "paragraph",  "list-item",
                                                     "table-row", "definition", "code-reference"};
    constexpr std::array<std::string_view, 5> kModes{"must", "must-not", "should", "may",
                                                     "descriptive"};
    LAPILLI_CHECK(clause.source_lines && clause.provenance && !clause.embedding);
    return {
        {"id", clause.id},
        {"documentId", clause.document_id.value()},
        {"explicitId", clause.explicit_id.value()},
        {"sourceFile", clause.source_file},
        {"heading", clause.heading},
        {"text", clause.text},
        {"unitKind", kKinds.at(static_cast<std::size_t>(clause.unit_kind.value()))},
        {"structuralAddress", clause.structural_address.value()},
        {"sourceLines", {{"start", clause.source_lines->start}, {"end", clause.source_lines->end}}},
        {"revisionHash", clause.revision_hash.value()},
        {"modality", kModes.at(static_cast<std::size_t>(clause.modality.value()))},
        {"domainRefs", clause.domain_refs.value()},
        {"symbolRefs", clause.symbol_refs.value()},
        {"codeReferences", clause.code_references.value()},
        {"provenance",
         {{"method", clause.provenance->kMethod},
          {"sourceRevision", clause.provenance->source_revision}}},
        {"embedding", nullptr}};
}
Json encode(const kb::ParsedOkfDocument& document) {
    constexpr std::array<std::string_view, 6> kTypes{"data", "feature", "interface",
                                                     "plan", "setup",   "test"};
    const auto& data = document.profile;
    auto profile = Json::object();
    if (data.type) profile["type"] = kTypes.at(static_cast<std::size_t>(*data.type));
    if (data.title) profile["title"] = *data.title;
    if (data.service) profile["service"] = *data.service;
    if (data.domain) profile["domain"] = *data.domain;
    if (data.status) profile["status"] = *data.status;
    auto& info = profile["anatomia"];
    info["kind"] = data.anatomia.kind;
    if (data.anatomia.id) info["id"] = *data.anatomia.id;
    info["generated"] = data.anatomia.generated;
    info["domainRefs"] = data.anatomia.domain_refs;
    info["symbolRefs"] = data.anatomia.symbol_refs;
    profile["raw"] = data.raw;
    auto clauses = Json::array();
    for (const auto& clause : document.clauses) clauses.push_back(clause_json(clause));
    constexpr std::array<std::string_view, 5> kRoutes{"authored-spec", "domain", "scene",
                                                      "scene-annotation", "generated"};
    return {{"route", kRoutes.at(static_cast<std::size_t>(document.route))},
            {"documentId", document.document_id},
            {"explicitDocumentId", document.explicit_document_id},
            {"profile", profile},
            {"sourceRevision", document.source_revision},
            {"sourceFile", document.source_file},
            {"clauses", clauses}};
}
constexpr auto kDocuments =
    "reproduce Node documents, every clause field, raw metadata and errors through both OKF APIs";
LAPILLI_TEST(kDocuments) {
    const auto oracle = lapilli::json::parse(lapilli::fs::read_file_or_throw("okf.json", 1000000));
    LAPILLI_CHECK(oracle.size() >= 9);
    for (const auto& [name, value] : oracle.items()) {
        const auto content = lapilli::fs::read_file_or_throw(name, 1000000);
        const auto parsed = kb::parse_okf_content(content, name);
        const auto read = kb::parse_okf_file(name);
        if (value.contains("error")) {
            LAPILLI_CHECK(!parsed && !read);
            LAPILLI_CHECK(parsed.error().code == kb::OkfError::InvalidType);
            LAPILLI_CHECK_EQ(parsed.error().message, value.at("error").get<std::string>());
            LAPILLI_CHECK_EQ(read.error().message, parsed.error().message);
            continue;
        }
        LAPILLI_CHECK(parsed && read);
        LAPILLI_CHECK_EQ(lapilli::json::stringify(encode(*parsed)),
                         lapilli::json::stringify(value));
        LAPILLI_CHECK_EQ(lapilli::json::stringify(encode(*read)), lapilli::json::stringify(value));
    }
}
Json main_sync() {
    return lapilli::json::parse(lapilli::fs::read_file_or_throw("main-sync.json", 1U << 20));
}
Json heading_json(std::string_view line, std::size_t max) {
    const auto found = kb::heading_line(line, max);
    if (!found) return nullptr;
    return Json{{"level", found->level}, {"text", found->text}};
}
constexpr auto kLines = "read headings, definitions, pairs and items of one line exactly like Node";
LAPILLI_TEST(kLines) {
    const auto oracle = main_sync().at("markdown");
    for (const auto& row : oracle.at("textAfterSpace")) {
        const auto found = kb::text_after_space(row.at(0).get<std::string>());
        LAPILLI_CHECK_EQ(found ? Json(*found) : Json(), row.at(1));
    }
    for (const auto& row : oracle.at("headingLine")) {
        const auto line = row.at(0).get<std::string>();
        LAPILLI_CHECK_EQ(heading_json(line, 1), row.at(1));
        LAPILLI_CHECK_EQ(heading_json(line, 3), row.at(2));
        LAPILLI_CHECK_EQ(heading_json(line, 6), row.at(3));
    }
    for (const auto& row : oracle.at("definitionLine")) {
        const auto found = kb::definition_line(row.at(0).get<std::string>());
        const auto actual = found ? Json{{"term", found->term}, {"text", found->text}} : Json();
        LAPILLI_CHECK_EQ(actual, row.at(1));
    }
    for (const auto& row : oracle.at("keyValueLine")) {
        const auto found = kb::key_value_line(row.at(0).get<std::string>());
        const auto actual = found ? Json{{"key", found->key}, {"value", found->value}} : Json();
        LAPILLI_CHECK_EQ(actual, row.at(1));
    }
}
constexpr auto kLineDocuments =
    "documents with nested lists, odd fields, labels, definitions and tables match Node";
LAPILLI_TEST(kLineDocuments) {
    const auto documents = main_sync().at("documents");
    LAPILLI_CHECK_EQ(documents.size(), 5U);
    for (const auto& row : documents) {
        const auto parsed = kb::parse_okf_content(row.at(1).get<std::string>(),
                                                  row.at(0).get<std::string>() + ".md");
        LAPILLI_CHECK(parsed);
        LAPILLI_CHECK_EQ(lapilli::json::stringify(encode(*parsed)),
                         lapilli::json::stringify(row.at(2)));
    }
}
constexpr auto kRoutes =
    "routing precedes generated suppression and retains labels, CRLF and unclosed frontmatter";
LAPILLI_TEST(kRoutes) {
    kb::OkfParserOptions options;
    options.domain_root = "Domain";
    options.generated_root = "domain";
    options.source_file = "";
    const auto mismatch = kb::parse_okf_content("test", "domain/spec.md", options);
    LAPILLI_CHECK(!mismatch && mismatch.error().code == kb::OkfError::DomainKindMismatch);
    options.domain_root.reset();
    options.annotation_root = "domain";
    const auto annotation = kb::parse_okf_content("test", "Domain/a.md", options);
    LAPILLI_CHECK(!annotation && annotation.error().code == kb::OkfError::AnnotationKindMismatch);
    options.annotation_root.reset();
    const auto generated = kb::parse_okf_content("test", "domain/a.md", options);
    LAPILLI_CHECK(generated && generated->source_file.empty() &&
                  generated->route == kb::ParsedOkfDocument::Route::Generated);
    const auto crlf = kb::parse_okf_content("# A\r\nB\rC", "a");
    const auto lf = kb::parse_okf_content("# A\nB\nC", "a");
    LAPILLI_CHECK(lf && crlf && encode(*lf) == encode(*crlf));
    const auto single = kb::parse_okf_content("---\ntitle: '\n---\n", "a");
    LAPILLI_CHECK(single && single->profile.raw.at("title") == "");
    const auto missing = kb::parse_okf_file("absent.md");
    LAPILLI_CHECK(!missing && missing.error().code == kb::OkfError::ReadFailed);
}
constexpr auto kIdentities =
    "typed durable IDs preserve the original digest and validate alias segments";
LAPILLI_TEST(kIdentities) {
    const auto oracle = lapilli::json::parse(lapilli::fs::read_file_or_throw("core.json", 100000));
    constexpr auto kKey = "_Ｆoo : 🦉";
    LAPILLI_CHECK_EQ(kb::domain_entity_id("repo", kKey).value(),
                     oracle.at("domain").get<std::string>());
    LAPILLI_CHECK_EQ(kb::program_domain_entity_id("repo", kKey).value(),
                     oracle.at("program").get<std::string>());
    LAPILLI_CHECK_EQ(kb::entry_point_entity_id("repo", kKey).value(),
                     oracle.at("entry").get<std::string>());
    LAPILLI_CHECK_EQ(kb::scene_entity_id("repo", kKey).value(),
                     oracle.at("scene").get<std::string>());
    LAPILLI_CHECK_EQ(kb::scene_element_entity_id("repo", "map", kKey).value(),
                     oracle.at("element").get<std::string>());
    LAPILLI_CHECK_EQ(kb::code_symbol_entity_id("repo", "cpp", kKey, "a.cpp").value(),
                     oracle.at("symbol").get<std::string>());
    LAPILLI_CHECK_EQ(kb::spec_document_entity_id("repo", kKey).value(),
                     oracle.at("document").get<std::string>());
    LAPILLI_CHECK_EQ(kb::spec_clause_entity_id("repo", kKey).value(),
                     oracle.at("clause").get<std::string>());
    LAPILLI_CHECK(!kb::stable_entity_id(kb::KnowledgeNodeKind::Domain, "x", "a//b"));
    LAPILLI_CHECK(!kb::entity_alias("x", "a", "v"));
    const auto alias = kb::entity_alias("domain:x/a", " title ", " v ");
    LAPILLI_CHECK(alias && alias->alias == "title" && alias->revision == "v");
}
constexpr auto kWriteRoot =
    "reject ambiguous and escaping roots, prefer explicit configuration and deduplicate "
    "directories";
LAPILLI_TEST(kWriteRoot) {
    kb::KnowledgeWriteRootInput input{
        "project", {}, std::vector<std::string>{"project/a/spec", "project/b/SPEC"}};
    auto root = kb::resolve_knowledge_write_root(input);
    LAPILLI_CHECK(!root && root.error().code == kb::WriteRootError::Ambiguous);
    input.spec_dirs->back() = "project/a/./spec";
    LAPILLI_CHECK(kb::resolve_knowledge_write_root(input));
    input.knowledge_write_root = "../elsewhere";
    root = kb::resolve_knowledge_write_root(input);
    LAPILLI_CHECK(!root && root.error().code == kb::WriteRootError::OutsideProject);
    input.knowledge_write_root = "project/private";
    root = kb::resolve_knowledge_write_root(input);
    LAPILLI_CHECK(root && root->ends_with("private"));
}
} // namespace
