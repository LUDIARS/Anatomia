#include "../../knowledge/derive_cases.hpp"
#include "cache/store.hpp"
#include "domains/authoring/document.hpp"
#include "domains/authoring/draft.hpp"
#include "domains/authoring/reconcile.hpp"

namespace anatomia::domains {
namespace {
namespace cases = knowledge::cases;
DraftInputs inputs() {
    SpecClause c{};
    c.id = "c1";
    c.heading = "Orders / Edit";
    c.source_file = "spec/orders.md";
    c.text = "Edit   an order.";
    return {{c}, {"src/order/a.ts", "src/order/b.ts", "README"}};
}
constexpr auto kDraft =
    "compare prompts, structural seeding, versioned cache keys and membership rules with Node";
LAPILLI_TEST(kDraft) {
    const auto row = cases::derive_fixture().at("workflow");
    const auto input = inputs();
    const auto modules = build_module_map(input.file_paths);
    LAPILLI_CHECK_EQ(modules.at(0).dir, "src/order");
    LAPILLI_CHECK_EQ(modules.at(0).files, 2U);
    LAPILLI_CHECK_EQ(assemble_draft_prompt(input), cases::field(row, "prompt"));
    const auto seeds = seed_drafts_from_structure(input);
    LAPILLI_CHECK_EQ(seeds.at(0).description, cases::field(row.at("seeds").front(), "description"));
    std::size_t calls = 0;
    auto cache = cache::create_memory_store();
    const DraftCompletion fixed = [&](auto) -> Expected<std::string, DomainDiagnostic> {
        ++calls;
        return cases::field(row, "reply");
    };
    const auto drafts = synthesize_domain_drafts(input, fixed, cache.get()).value();
    LAPILLI_CHECK_EQ(synthesize_domain_drafts(input, fixed, cache.get()).value().size(), 1U);
    LAPILLI_CHECK_EQ(calls, 1U);
    LAPILLI_CHECK(cache->get(cases::field(row, "draftKey")).has_value());
    const auto editable = draft_to_editable_def(drafts.front()).value();
    LAPILLI_CHECK_EQ(lapilli::json::stringify(authoring::editable_json(editable)),
                     lapilli::json::stringify(row.at("editable")));
    LAPILLI_CHECK(parse_drafts("[broken]").value().empty());
    LAPILLI_CHECK(!parse_drafts(R"([{"name":"unassigned"}])"));
    LAPILLI_CHECK_EQ(to_domain_def(editable).value().preset_rules.size(), 1U);
    LAPILLI_CHECK_EQ(domain_file_name(drafts.front().name).value(), cases::field(row, "file"));
}
constexpr auto kStore =
    "preserve array documents and manual locks and exclude the builtins selection file";
LAPILLI_TEST(kStore) {
    cases::Directory dir;
    const auto path = dir.scratch_path() / "spec/domains";
    const auto root = lapilli::fs::to_utf8(dir.scratch_path());
    const auto docs = domains_dir(root);
    const auto row = cases::derive_fixture().at("workflow");
    const auto draft = parse_drafts(cases::field(row, "reply")).value();
    const auto def = draft_to_editable_def(draft.front()).value();
    LAPILLI_CHECK(editable_domain_document_paths(docs).value().empty());
    auto first = row.at("editable");
    first.erase("source");
    auto other = first;
    other["name"] = "Clocks";
    lapilli::fs::write_file(path / "both.json",
                            lapilli::json::stringify(Json::array({first, other})));
    lapilli::fs::write_file(path / "builtins.json", "{}");
    const auto existing = load_editable_domains(docs).value();
    LAPILLI_CHECK_EQ(existing.size(), 2U);
    LAPILLI_CHECK_EQ(existing.front().source, DomainSource::Manual);
    auto change = draft;
    change.front().description = "Changed";
    change.front().path_patterns = {"[", "src/order/"};
    const auto kept = reconcile_drafts(existing, change).value();
    LAPILLI_CHECK_EQ(kept.preserved.at(0), "Orders");
    const auto updated = reconcile_drafts(existing, change, {true}).value();
    LAPILLI_CHECK_EQ(updated.updated.at(0), "Orders");
    const auto saved = save_editable_domains(docs, updated.merged).value();
    LAPILLI_CHECK_EQ(saved.size(), 1U);
    const auto loaded = load_editable_domains(docs).value();
    LAPILLI_CHECK_EQ(loaded.at(0).definition->description, "Changed");
    LAPILLI_CHECK_EQ(loaded.at(0).definition->preset_rules.size(), 1U);
    LAPILLI_CHECK_EQ(loaded.at(1).definition->name, "Clocks");
    const std::vector<EditableDomainDef> duplicates{def, def};
    LAPILLI_CHECK(!save_editable_domains(docs, duplicates));
    lapilli::fs::write_file(path / "bad.json", "null");
    LAPILLI_CHECK(!load_editable_domains(docs));
    LAPILLI_CHECK_EQ(load_editable_domains(docs, {true}).value().size(), 2U);
}
} // namespace
} // namespace anatomia::domains
