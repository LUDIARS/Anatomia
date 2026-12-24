// Domain: domain-modeling
#include "knowledge/base/identity.hpp"
#include "knowledge/base/okf_types.hpp"
#include "knowledge/base/write_root.hpp"

#include <lapilli/test/check.hpp>

#include <concepts>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::knowledge {
namespace {

using DocumentResult = Expected<ParsedOkfDocument, OkfDiagnostic>;
static_assert(std::same_as<ParseOkfContent, DocumentResult(std::string_view, std::string_view,
                                                           const OkfParserOptions&) noexcept>);
static_assert(
    std::same_as<ParseOkfFile, DocumentResult(std::string_view, const OkfParserOptions&) noexcept>);
static_assert(std::same_as<decltype(ParsedOkfDocument::clauses), std::vector<SpecClause>>);
static_assert(requires(const KnowledgeWriteRootInput& project) {
    {
        stable_entity_id(KnowledgeNodeKind::SpecDocument, "project", "doc")
    } -> std::same_as<Expected<std::string, IdentityError>>;
    {
        resolve_knowledge_write_root(project)
    } noexcept -> std::same_as<Expected<std::string, WriteRootDiagnostic>>;
});

constexpr auto kRouting = "OKF routing options own their inputs and preserve missing roots";
LAPILLI_TEST(kRouting) {
    OkfParserOptions options;
    options.project_id = "project";
    options.source_file = "spec/a.md";
    options.annotation_root = "";
    const auto saved = options;
    options.source_file.reset();
    options.annotation_root.reset();
    LAPILLI_CHECK_EQ(saved.source_file.value(), "spec/a.md");
    LAPILLI_CHECK_EQ(saved.project_id.value(), "project");
    LAPILLI_CHECK(saved.annotation_root.value().empty());
    LAPILLI_CHECK(!saved.generated_root && !saved.domain_root);
}

constexpr auto kDocument =
    "a parsed document owns its clauses and a diagnostic keeps embedded NULs";
LAPILLI_TEST(kDocument) {
    ParsedOkfDocument doc;
    doc.route = ParsedOkfDocument::Route::AuthoredSpec;
    doc.clauses.emplace_back().document_id = "doc";
    const DocumentResult result = doc;
    doc.clauses.clear();
    LAPILLI_CHECK_EQ(result.value().clauses.at(0).document_id.value(), "doc");

    const DocumentResult failure =
        Unexpected(OkfDiagnostic{OkfError::InvalidType, std::string("x\0y", 3)});
    LAPILLI_CHECK(!failure);
    LAPILLI_CHECK(failure.error().code == OkfError::InvalidType);
    LAPILLI_CHECK_EQ(failure.error().message.size(), 3U);
    LAPILLI_CHECK_EQ(failure.error().message.at(2), 'y');
}

} // namespace
} // namespace anatomia::knowledge
