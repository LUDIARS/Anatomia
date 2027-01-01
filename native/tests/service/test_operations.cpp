// Domain: delivery-surface
#include "knowledge/code_symbol.hpp"
#include "knowledge/log.hpp"
#include "operations.hpp"
#include "service/contract.hpp"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace anatomia::service;
using namespace anatomia::service::test;
namespace knowledge = anatomia::knowledge;
using portus::ChainState;
using portus::UnitStatus;

constexpr auto kDomainMap = static_cast<std::uint16_t>(OperationNumber::DomainMapRead);
constexpr auto kCodeGraph = static_cast<std::uint16_t>(OperationNumber::CodeGraphSelect);
constexpr auto kSymbolSearch = static_cast<std::uint16_t>(OperationNumber::CodeSymbolSearch);
constexpr int kInvalid = static_cast<int>(ServiceError::InvalidArgument);
constexpr int kForbidden = static_cast<int>(ServiceError::Forbidden);

// Three functions in a call chain. The definitions give the first file to the domain `order`.
std::string add_shop(Operations& operations) {
    operations.tree.write("shop/src/order.ts",
                          "import { total } from './price';\n\n"
                          "export function placeOrder(n: number) { return total(n); }\n");
    operations.tree.write("shop/src/price.ts",
                          "export function total(n: number) { return withTax(n); }\n"
                          "export function withTax(n: number) { return n * 1.1; }\n");
    operations.tree.write(
        "shop/spec/domains/order.domain.json",
        R"({"name":"order","description":"Orders","presetRules":[],"templateRules":[],)"
        R"("membership":[{"pathPattern":"^src/order\\.ts$"}],"cardTemplate":"","specRefs":[]})");
    return operations.add_project("shop");
}

// Approve domains "a", "b" and "c". The first owns a present and a vanished symbol.
std::string approve_domains(const Operations& operations, const std::string& project,
                            const std::string& anchor_path) {
    const auto root = operations.tree.file("shop");
    const auto log =
        lapilli::fs::to_utf8(root / "spec/data/domain-map" / (project + ".knowledge.jsonl"));
    std::filesystem::create_directories(root / "spec/data/domain-map");
    const knowledge::RevisionEvidence revision{.source_revision = "sha256:0",
                                               .content_fingerprint = "test",
                                               .source_path = {},
                                               .source_range = {}};
    knowledge::KnowledgeTransactionDraft draft;
    draft.transaction_id = "t1";
    draft.analysis_snapshot_id = "analysis:0";
    draft.source_revisions = anatomia::Json::object({{"code", "sha256:0"}});
    draft.origin = knowledge::KnowledgeTransactionDraft::Origin::HumanApproval;
    draft.provenance.approval.kind = knowledge::KnowledgeTransactionDraft::Approval::Kind::Human;
    const auto node = [&](const std::string& id, knowledge::KnowledgeNodeKind kind,
                          std::optional<anatomia::Json> data) {
        draft.operations.emplace_back(knowledge::UpsertNode{{.id = id,
                                                             .kind = kind,
                                                             .aliases = {},
                                                             .revision = revision,
                                                             .data = std::move(data)}});
    };
    const auto domain = knowledge::KnowledgeNodeKind::Domain;
    node("domain:c", domain, anatomia::Json{{"name", "C"}, {"purpose", std::string(500, 'p')}});
    node("domain:a", domain, anatomia::Json{{"name", "A"}, {"purpose", "Takes orders"}});
    node("domain:b", domain, std::nullopt);
    const auto symbol = knowledge::describe_code_symbol(
        project, lapilli::fs::to_utf8(root),
        {.id = anatomia::AnchorId{"any"},
         .name = "placeOrder",
         .signature = {},
         .signature_shape = {},
         .source_range = {.start = {}, .end = {}, .file_path = anchor_path}},
        "sha256:0");
    LAPILLI_CHECK(symbol);
    for (const auto& id : {symbol->symbol_id, std::string("code:gone")}) {
        node(id, knowledge::KnowledgeNodeKind::CodeSymbol, std::nullopt);
        draft.operations.emplace_back(
            knowledge::UpsertEdge{{.id = "owns:" + id,
                                   .kind = knowledge::KnowledgeEdgeKind::DomainOwnsCode,
                                   .from = "domain:a",
                                   .to = id,
                                   .evidence = {}}});
    }
    const auto written = knowledge::write_knowledge_transaction(log, draft, std::nullopt);
    LAPILLI_CHECK(written);
    return written->transaction_hash;
}

std::vector<std::string> texts(const Json& rows, const char* key) {
    std::vector<std::string> out;
    for (const auto& row : rows.items()) out.push_back(row.at(key).as_string());
    return out;
}
using Texts = std::vector<std::string>;
} // namespace

LAPILLI_TEST("the approved domains come in pages, with what the code still holds of them") {
    Operations operations;
    const auto project = add_shop(operations);
    const auto head = approve_domains(
        operations, project, lapilli::fs::to_utf8(operations.tree.file("shop/src/order.ts")));
    const auto all = operations.run(kDomainMap, Json::object({{"project", project}}));
    LAPILLI_CHECK_EQ(all.state, ChainState::succeeded);
    const auto& declared = all.result("declarations");
    LAPILLI_CHECK_EQ(declared.at("knowledgeHead").as_string(), head);
    LAPILLI_CHECK_EQ(texts(declared.at("domains"), "id"),
                     (Texts{"domain:a", "domain:b", "domain:c"}));
    LAPILLI_CHECK_EQ(texts(declared.at("domains"), "name"), (Texts{"A", "domain:b", "C"}));
    LAPILLI_CHECK_EQ(declared.at("domains").items().at(2).at("purpose").as_string().size(), 400U);
    const auto& rows = all.result("domains").at("domains");
    LAPILLI_CHECK_EQ(texts(rows, "implementationStatus"),
                     (Texts{"implemented", "missing", "missing"}));
    LAPILLI_CHECK_EQ(rows.items().at(0).at("implementors").as_number(), 1.0);
    LAPILLI_CHECK(all.data.at("sourceRevision") == all.result("analysis").at("sourceRevision"));
    const auto& revision = all.data.at("sourceRevision").as_string();
    LAPILLI_CHECK(revision.starts_with("sha256:"));
    LAPILLI_CHECK_EQ(revision.size(), 39U);
    LAPILLI_CHECK_EQ(revision.find_first_not_of("0123456789abcdef", 7), std::string::npos);
    LAPILLI_CHECK_EQ(all.data.at("total").as_number(), 3.0);
    LAPILLI_CHECK(all.data.at("next").is_null());

    const auto page =
        operations.run(kDomainMap, Json::object({{"project", project}, {"limit", 2}}));
    LAPILLI_CHECK_EQ(page.data.at("next").as_string(), "domain:b");
    const auto rest = operations.run(
        kDomainMap, Json::object({{"project", project}, {"limit", 2}, {"after", "domain:b"}}));
    LAPILLI_CHECK_EQ(texts(rest.result("domains").at("domains"), "id"), (Texts{"domain:c"}));
    LAPILLI_CHECK(rest.result("domains").at("next").is_null());

    const auto lost =
        operations.run(kDomainMap, Json::object({{"project", project}, {"after", "domain:x"}}));
    LAPILLI_CHECK_EQ(lost.state, ChainState::failed);
    LAPILLI_CHECK_EQ(lost.failure("declarations"), "cursor-invalid");
    LAPILLI_CHECK_EQ(lost.unit("analysis").status, UnitStatus::skipped);
}

LAPILLI_TEST("no record yet is an empty map, and a broken record is a failure") {
    Operations operations;
    const auto project = add_shop(operations);
    const auto params = Json::object({{"project", project}});
    const auto empty = operations.run(kDomainMap, params);
    LAPILLI_CHECK_EQ(empty.state, ChainState::succeeded);
    LAPILLI_CHECK(empty.data.at("knowledgeHead").is_null());
    LAPILLI_CHECK(empty.result("domains").at("domains").items().empty());

    operations.tree.write("plain/a.ts", "export function a() { return 1; }\n");
    const auto plain =
        operations.run(kDomainMap, Json::object({{"project", operations.add_project("plain")}}));
    LAPILLI_CHECK_EQ(plain.state, ChainState::succeeded);

    operations.tree.write("shop/spec/data/domain-map/" + project + ".knowledge.jsonl",
                          "{\"secret\":\"fixture\"}\n");
    const auto broken = operations.run(kDomainMap, params);
    LAPILLI_CHECK_EQ(broken.state, ChainState::failed);
    LAPILLI_CHECK_EQ(broken.failure("declarations"), "declaration-invalid");
}

LAPILLI_TEST("a part of the graph is chosen by domain, term and anchor, and calls are followed") {
    Operations operations;
    const auto project = add_shop(operations);
    const auto select = [&](Json params) {
        params.set("project", project);
        auto out = operations.run(kCodeGraph, std::move(params));
        LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
        return out;
    };
    const auto domain = select(Json::object({{"domains", Json::array({"ORDER", "none"})}}));
    const auto& chosen = domain.result("select");
    LAPILLI_CHECK_EQ(texts(chosen.at("nodes"), "name"), (Texts{"placeOrder"}));
    const auto& node = chosen.at("nodes").items().at(0);
    LAPILLI_CHECK_EQ(node.at("path").as_string(), "src/order.ts");
    LAPILLI_CHECK_EQ(node.at("startLine").as_number(), 3.0);
    LAPILLI_CHECK_EQ(node.at("domain").as_string(), "order");
    LAPILLI_CHECK_EQ(node.at("kind").as_string(), "function");
    LAPILLI_CHECK_EQ(chosen.at("unknown").items().at(0).as_string(), "none");
    LAPILLI_CHECK(!chosen.at("truncated").as_bool(true));

    const auto anchor = Json::array({node.at("id")});
    const auto near = select(Json::object({{"symbols", anchor}, {"depth", 1}}));
    LAPILLI_CHECK_EQ(texts(near.result("select").at("nodes"), "name"),
                     (Texts{"placeOrder", "total"}));
    LAPILLI_CHECK_EQ(near.result("select").at("edges").items().size(), 1U);
    const auto far = select(Json::object({{"symbols", anchor}, {"depth", 2}}));
    LAPILLI_CHECK_EQ(far.data.at("nodes").as_number(), 3.0);
    LAPILLI_CHECK_EQ(far.data.at("edges").as_number(), 2.0);

    const auto cut = select(Json::object({{"symbols", anchor}, {"depth", 2}, {"limit", 1}}));
    LAPILLI_CHECK_EQ(cut.data.at("nodes").as_number(), 1.0);
    LAPILLI_CHECK(cut.data.at("truncated").as_bool());
    const auto terms = select(Json::object({{"terms", Json::array({"PRICE", "zz"})}}));
    LAPILLI_CHECK_EQ(texts(terms.result("select").at("nodes"), "name"),
                     (Texts{"total", "withTax"}));
    LAPILLI_CHECK_EQ(terms.result("select").at("unknown").items().size(), 1U);
}

LAPILLI_TEST("a request that does not fit is refused before anything runs") {
    Operations operations;
    const auto project = add_shop(operations);
    const auto refused = [&](std::uint16_t operation, Json params, int code) {
        const auto out = operations.run(operation, std::move(params));
        LAPILLI_CHECK_EQ(out.end, celeritas::ChainEnd::Refused);
        LAPILLI_CHECK_EQ(out.code(), code);
        return out.refused->message;
    };
    LAPILLI_CHECK_EQ(refused(kDomainMap, Json::object({{"project", "unknown"}}), kForbidden),
                     "not allowed");
    LAPILLI_CHECK_EQ(refused(kDomainMap, Json::object({{"project", "../shop"}}), kInvalid),
                     "project must be a project id");
    refused(kDomainMap, Json::object({{"project", project}, {"limit", 501}}), kInvalid);
    refused(kDomainMap, Json::object({{"project", project}, {"extra", 1}}), kInvalid);
    refused(kCodeGraph, Json::object({{"project", project}}), kInvalid);
    refused(kCodeGraph, Json::object({{"project", project}, {"terms", Json::array({"a"})}}),
            kInvalid);
    refused(kCodeGraph, Json::object({{"project", project}, {"terms", Json::array({"ab", "ab"})}}),
            kInvalid);
}

LAPILLI_TEST("another registered service may not use operations made for praeforma") {
    Operations operations("memoria");
    const auto project = add_shop(operations);
    const auto out = operations.run(kDomainMap, Json::object({{"project", project}}));
    LAPILLI_CHECK_EQ(out.code(), kForbidden);
}

LAPILLI_TEST("a failed analysis keeps the declarations, and the process stays up for a job") {
    Operations operations;
    const auto project = add_shop(operations);
    LAPILLI_CHECK(eventually([&] { return !operations.services->take_activity(); }));
    std::filesystem::remove_all(operations.tree.file("shop"));
    const auto gone = operations.run(
        kCodeGraph, Json::object({{"project", project}, {"terms", Json::array({"order"})}}));
    LAPILLI_CHECK_EQ(gone.state, ChainState::failed);
    LAPILLI_CHECK_EQ(gone.failure("analysis"), "source-unreadable");
    LAPILLI_CHECK_EQ(gone.unit("select").status, UnitStatus::skipped);
    LAPILLI_CHECK(operations.services->take_activity());
}

LAPILLI_TEST("words are counted in names and paths, and the symbols with most of them come first") {
    Operations operations("concordia");
    const auto project = add_shop(operations);
    const auto terms = Json::array({"PRICE", "tax", "zz"});
    const auto out =
        operations.run(kSymbolSearch, Json::object({{"project", project}, {"terms", terms}}));
    LAPILLI_CHECK_EQ(out.state, ChainState::succeeded);
    const auto& found = out.result("search");
    LAPILLI_CHECK_EQ(texts(found.at("counts"), "term"), (Texts{"PRICE", "tax", "zz"}));
    LAPILLI_CHECK_EQ(found.at("counts").items().at(0).at("matches").as_number(), 2.0);
    LAPILLI_CHECK_EQ(found.at("counts").items().at(1).at("matches").as_number(), 1.0);
    LAPILLI_CHECK_EQ(found.at("counts").items().at(2).at("matches").as_number(), 0.0);
    LAPILLI_CHECK_EQ(texts(found.at("hits"), "name"), (Texts{"withTax", "total"}));
    LAPILLI_CHECK_EQ(out.data.at("nodes").as_number(), 3.0);
    LAPILLI_CHECK_EQ(out.data.at("edges").as_number(), 2.0);
    LAPILLI_CHECK(!out.data.at("stale").as_bool(true));
    const auto one = operations.run(
        kSymbolSearch, Json::object({{"project", project}, {"terms", terms}, {"limit", 1}}));
    LAPILLI_CHECK_EQ(one.data.at("hits").as_number(), 1.0);
    LAPILLI_CHECK_EQ(operations.run(kSymbolSearch, Json::object({{"project", project}})).code(),
                     kInvalid);
}

LAPILLI_TEST("an older analysis answers at once when the caller takes it") {
    Operations operations("concordia");
    const auto project = add_shop(operations);
    const auto search = [&](bool stale) {
        return operations.run(kSymbolSearch, Json::object({{"project", project},
                                                           {"terms", Json::array({"total"})},
                                                           {"allowStale", stale}}));
    };
    const auto never = search(true);
    LAPILLI_CHECK_EQ(never.state, ChainState::failed);
    LAPILLI_CHECK_EQ(never.failure("analysis"), "not-analyzed");
    const auto first = search(false);
    LAPILLI_CHECK_EQ(first.state, ChainState::succeeded);
    const auto same = search(true);
    LAPILLI_CHECK(!same.data.at("stale").as_bool(true));
    LAPILLI_CHECK(same.result("analysis").at("cacheHit").as_bool());

    operations.tree.write("shop/src/more.ts", "export function totals() { return 2; }\n");
    const auto old = search(true);
    LAPILLI_CHECK(old.data.at("stale").as_bool());
    LAPILLI_CHECK(old.data.at("sourceRevision") == first.data.at("sourceRevision"));
    LAPILLI_CHECK_EQ(old.data.at("hits").as_number(), 1.0);
    LAPILLI_CHECK_EQ(search(false).data.at("hits").as_number(), 2.0);
}
