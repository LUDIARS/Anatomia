#include "cases.hpp"
#include "common/js/text.hpp"
#include "knowledge/base/okf_parser.hpp"
#include "knowledge/base/write_root.hpp"
#include "knowledge/generation.hpp"

#include <map>
#include <utility>

namespace anatomia::knowledge {
namespace {
detail::PathLess recorded_order(const Json& fixture) {
    // This is the observed pairwise Node ordering, including ties, not a sort by expected rank.
    std::map<std::pair<std::string, std::string>, int> orders;
    for (const auto& pair : fixture.at("comparisons")) {
        orders.emplace(std::pair{pair.at(0).get<std::string>(), pair.at(1).get<std::string>()},
                       pair.at(2).get<int>());
    }
    return [orders = std::move(orders)](std::string_view a, std::string_view b) {
        return orders.at({std::string{a}, std::string{b}}) < 0;
    };
}

GeneratedWriteRequest request_for(const cases::Directory& temp) {
    GeneratedWriteRequest request;
    request.generated_root = lapilli::fs::to_utf8(temp.scratch_path() / "generated");
    request.source_revision = "git:a";
    request.source_fingerprint = "sha256:source";
    request.projection_schema = 2;
    request.artifacts = {
        {"Z/one.md", "a\r\nb\r", "scene:p/0"},
        {"./é.md", "é", "scene:p/1"},
        {"é.md", "é", "scene:p/2"},
        {"a\\two.md", "あ\n", "scene:p/3"},
        {"a/10", "10", "scene:p/4"},
        {"a/2", "2", "scene:p/5"},
        {"Ω.bin",
         std::vector<std::byte>{std::byte{0}, std::byte{13}, std::byte{10}, std::byte{255}},
         "scene:p/6"}};
    return request;
}

void check_published_bytes(const KnowledgeResult<GeneratedWriteResult>& first, const Json& fixture,
                           const std::filesystem::path& root) {
    LAPILLI_CHECK(first);
    LAPILLI_CHECK_EQ(first->written.size(), fixture.at("files").size());
    for (std::size_t i = 0; i < first->written.size(); ++i) {
        const auto& file = fixture.at("files").at(i);
        LAPILLI_CHECK_EQ(first->written[i], file.at(0).get<std::string>());
        const auto bytes = cases::read_bytes(root / lapilli::fs::from_utf8(first->written[i]));
        LAPILLI_CHECK_EQ(lapilli::crypto::to_hex(bytes), file.at(1).get<std::string>());
    }
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "manifest.json"),
                     fixture.at("manifest").get<std::string>());
}

void check_first_write(const GeneratedWriteRequest& request, const detail::PathLess& less,
                       const Json& fixture, const std::filesystem::path& root) {
    const auto first = detail::publish_artifacts(request, less);
    check_published_bytes(first, fixture, root);
}

void check_repairs(GeneratedWriteRequest request, const detail::PathLess& less, const Json& fixture,
                   const std::filesystem::path& root) {
    request.artifacts.at(0).content = "a\nb\n";
    const auto second = detail::publish_artifacts(request, less);
    LAPILLI_CHECK(second && second->written.empty());
    LAPILLI_CHECK_EQ(second->unchanged, fixture.at("unchanged").get<std::vector<std::string>>());
    lapilli::fs::write_file(root / "a/2", "changed");
    const auto repair = detail::publish_artifacts(request, less);
    LAPILLI_CHECK(repair);
    LAPILLI_CHECK_EQ(repair->written, std::vector<std::string>{"a/2"});
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "a/2"), "2");
}

constexpr auto kPublish =
    "match Node file and manifest bytes, repair drift, remove only owned paths";
LAPILLI_TEST(kPublish) {
    const cases::Directory temp;
    auto request = request_for(temp);
    const auto root = lapilli::fs::from_utf8(request.generated_root);
    lapilli::fs::write_file(root / "human.md", "human\n");
    const auto fixture = cases::node_fixture().at("artifacts");
    const auto less = recorded_order(fixture);
    check_first_write(request, less, fixture, root);
    check_repairs(request, less, fixture, root);
    request.artifacts.clear();
    const auto removed = detail::publish_artifacts(request, less);
    LAPILLI_CHECK(removed);
    LAPILLI_CHECK_EQ(removed->removed, fixture.at("removed").get<std::vector<std::string>>());
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "human.md"), "human\n");
    LAPILLI_CHECK(!std::filesystem::exists(root / "a/2"));
    LAPILLI_CHECK(!std::filesystem::exists(root / ".anatomia.lock"));
}

void check_failed_rename(GeneratedWriteRequest& request, const detail::PathLess& less) {
    request.artifacts = {{"a/2", "changed", "scene:p/5"}, {"a/./2", "changed", "scene:p/5"}};
    bool failed = false;
    try {
        const auto published = detail::publish_artifacts(request, less);
        LAPILLI_CHECK(!published);
    } catch (const std::filesystem::filesystem_error& error) {
        failed = error.code() == std::errc::no_such_file_or_directory;
    }
    LAPILLI_CHECK(failed);
}

constexpr auto kRestore = "roll back an earlier rename if a later staged file is missing";
LAPILLI_TEST(kRestore) {
    const cases::Directory temp;
    auto request = request_for(temp);
    const auto root = lapilli::fs::from_utf8(request.generated_root);
    const auto fixture = cases::node_fixture().at("artifacts");
    const auto less = recorded_order(fixture);
    LAPILLI_CHECK(detail::publish_artifacts(request, less));
    check_failed_rename(request, less);
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "a/2"), fixture.at("restored").get<std::string>());
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "manifest.json"),
                     fixture.at("manifest").get<std::string>());
    LAPILLI_CHECK(!std::filesystem::exists(root / ".anatomia.lock"));
}

constexpr auto kPaths = "reject unsafe, reserved and duplicate names before replacing files";
LAPILLI_TEST(kPaths) {
    const cases::Directory temp;
    auto request = request_for(temp);
    const auto less = recorded_order(cases::node_fixture().at("artifacts"));
    for (const auto* path : {"../outside", "a//two", "/abs", "manifest.json", "./.anatomia.lock",
                             ".manifest-id.tmp", "a/", "a\\..\\two", ""}) {
        request.artifacts.at(0).path = path;
        const auto unsafe = detail::publish_artifacts(request, less);
        LAPILLI_CHECK(!unsafe);
        LAPILLI_CHECK(unsafe.error().message.starts_with("generated artifact path is unsafe: "));
    }
    request.artifacts.at(0).path = "./a/two.md";
    auto duplicate = detail::publish_artifacts(request, less);
    LAPILLI_CHECK(!duplicate);
    LAPILLI_CHECK_EQ(duplicate.error().message, "generated artifact paths must be unique");
    LAPILLI_CHECK(!std::filesystem::exists(temp.scratch_path() / "outside"));
}

constexpr auto kStale = "reject changed revisions and foreign locks without replacing the old set";
LAPILLI_TEST(kStale) {
    const cases::Directory temp;
    auto request = request_for(temp);
    const auto root = lapilli::fs::from_utf8(request.generated_root);
    const auto less = recorded_order(cases::node_fixture().at("artifacts"));
    LAPILLI_CHECK(detail::publish_artifacts(request, less));
    const auto old = cases::read_bytes(root / "manifest.json");
    request.artifacts.clear();
    request.read_current_knowledge_head = []() -> KnowledgeResult<std::optional<std::string>> {
        return std::optional<std::string>{"new"};
    };
    auto conflict = detail::publish_artifacts(request, less);
    LAPILLI_CHECK(!conflict && conflict.error().code == KnowledgeError::StaleRevision);
    request.read_current_knowledge_head = {};
    request.read_current_source_revision = []() -> KnowledgeResult<std::string> {
        return std::string{"git:b"};
    };
    auto stale = detail::publish_artifacts(request, less);
    LAPILLI_CHECK(!stale && stale.error().message.starts_with("source revision changed"));
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "manifest.json"), old);
    lapilli::fs::write_file(root / ".anatomia.lock", "busy");
    auto busy = detail::publish_artifacts(request, less);
    LAPILLI_CHECK(!busy && busy.error().code == KnowledgeError::Conflict);
    LAPILLI_CHECK_EQ(cases::read_bytes(root / ".anatomia.lock"), "busy");
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "Z/one.md"), "a\nb\n");
}

constexpr auto kPublicWriter =
    "publish and restore Node artifact bytes with the integrated en-US comparator";
LAPILLI_TEST(kPublicWriter) {
    const cases::Directory temp;
    auto request = request_for(temp);
    const auto root = lapilli::fs::from_utf8(request.generated_root);
    lapilli::fs::write_file(root / "human.md", "human\n");
    const auto fixture = cases::node_fixture().at("artifacts");
    LAPILLI_CHECK_EQ(fixture.at("comparisons").size(), 64U);
    for (const auto& pair : fixture.at("comparisons")) {
        const auto cmp =
            js::locale_compare(pair.at(0).get<std::string>(), pair.at(1).get<std::string>());
        LAPILLI_CHECK(cmp);
        LAPILLI_CHECK_EQ(*cmp, pair.at(2));
    }
    const auto first = write_generated_artifacts(request);
    check_published_bytes(first, fixture, root);
    request.artifacts.at(0).content = "a\nb\n";
    const auto second = write_generated_artifacts(request);
    LAPILLI_CHECK(second && second->written.empty());
    LAPILLI_CHECK_EQ(second->unchanged, fixture.at("unchanged").get<std::vector<std::string>>());
    request.artifacts = {{"a/2", "changed", "scene:p/5"}, {"a/./2", "changed", "scene:p/5"}};
    const auto collision = write_generated_artifacts(request);
    LAPILLI_CHECK(!collision && collision.error().code == KnowledgeError::Io);
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "manifest.json"),
                     fixture.at("manifest").get<std::string>());
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "a/2"), fixture.at("restored").get<std::string>());
    request.artifacts.clear();
    const auto removed = write_generated_artifacts(request);
    LAPILLI_CHECK(removed);
    LAPILLI_CHECK_EQ(removed->removed, fixture.at("removed").get<std::vector<std::string>>());
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "human.md"), "human\n");
    LAPILLI_CHECK(!std::filesystem::exists(root / ".anatomia.lock"));
}

constexpr auto kGeneratedOkf =
    "publish generated OKF under the project write root and read its Node identity";
LAPILLI_TEST(kGeneratedOkf) {
    const cases::Directory temp;
    const auto spec = temp.scratch_path() / "spec";
    LAPILLI_CHECK(std::filesystem::create_directory(spec));
    const auto selected =
        resolve_knowledge_write_root({lapilli::fs::to_utf8(temp.scratch_path()), {}, {}});
    LAPILLI_CHECK(selected);
    LAPILLI_CHECK(std::filesystem::equivalent(lapilli::fs::from_utf8(*selected), spec));
    const auto root = lapilli::fs::from_utf8(*selected) / "data" / "generated" / "anatomia";
    const auto bytes =
        cases::read_bytes("../../../fuzz/knowledge/corpus/okf_parser/generated.seed");
    const auto oracle =
        lapilli::json::parse(cases::read_bytes("../06/okf.json")).at("generated.seed");
    GeneratedWriteRequest request;
    request.generated_root = lapilli::fs::to_utf8(root);
    request.source_revision = oracle.at("sourceRevision").get<std::string>();
    request.source_fingerprint = "sha256:source";
    const auto id = oracle.at("documentId").get<std::string>();
    request.artifacts.push_back({"note.md", bytes, id});
    const auto result = write_generated_artifacts(request);
    LAPILLI_CHECK(result);
    LAPILLI_CHECK_EQ(result->written, std::vector<std::string>{"note.md"});
    LAPILLI_CHECK_EQ(cases::read_bytes(root / "note.md"), bytes);
    OkfParserOptions options;
    options.generated_root = request.generated_root;
    options.source_file = oracle.at("sourceFile").get<std::string>();
    const auto document = parse_okf_file(lapilli::fs::to_utf8(root / "note.md"), options);
    LAPILLI_CHECK(document && document->route == ParsedOkfDocument::Route::Generated);
    LAPILLI_CHECK_EQ(document->source_revision, request.source_revision);
    LAPILLI_CHECK_EQ(document->document_id, id);
    LAPILLI_CHECK_EQ(document->explicit_document_id, oracle.at("explicitDocumentId").get<bool>());
    LAPILLI_CHECK_EQ(document->source_file, oracle.at("sourceFile").get<std::string>());
    LAPILLI_CHECK_EQ(document->profile.raw, oracle.at("profile").at("raw"));
    LAPILLI_CHECK(document->clauses.empty() && document->profile.anatomia.generated);
}
} // namespace
} // namespace anatomia::knowledge
