#include "core/analyze.hpp"
#include "domains/discovery/investigate_orphans.hpp"
#include "domains/discovery/json.hpp"
#include "modules/types.hpp"
#include "web/checkout.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <string>

namespace anatomia::domains::discovery {
namespace {
// Replace the owners and identities named by one recorded case.
void arrange(core::AnalysisContext& context, const Json& row) {
    context.domains.reset();
    if (row.contains("domains")) {
        auto& domains = context.domains.emplace();
        for (const auto& item : row.at("domains")) {
            auto& domain = domains.emplace_back();
            domain.domain = item.at(0).get<std::string>();
            if (!item.at(1).is_null())
                domain.role = item.at(1) == "policy" ? DomainRole::Policy : DomainRole::Semantic;
            for (const auto& index : item.at(2))
                domain.implementors.push_back(
                    context.functions.at(index.get<std::size_t>()).id.value());
        }
    }
    if (row.contains("unnamed"))
        for (const auto& index : row.at("unnamed"))
            context.functions.at(index.get<std::size_t>()).id.reset();
    if (row.contains("unshaped"))
        for (const auto& index : row.at("unshaped"))
            context.functions.at(index.get<std::size_t>()).signature_shape = "";
    if (row.contains("repoPath")) context.repo_path = row.at("repoPath").get<std::string>();
}

constexpr auto kInvestigations =
    "ownership, module groups, thresholds, relative paths and evidence hashes match Node";
LAPILLI_TEST(kInvestigations) {
    const auto golden =
        lapilli::json::parse(lapilli::fs::read_file_or_throw("discovery.json", 1U << 20));
    const web::test::Checkout checkout;
    checkout.write_all("repo", golden.at("files"));
    core::AnalyzeOptions quiet;
    quiet.quiet = true;
    const auto analyzed = core::analyze("repo", quiet);
    LAPILLI_CHECK(analyzed);
    std::size_t failures = 0;
    for (const auto& row : golden.at("cases")) {
        auto context = *analyzed;
        arrange(context, row);
        OrphanInvestigationOptions options;
        if (row.contains("options")) {
            const auto& wanted = row.at("options");
            if (wanted.contains("minGroupFunctions"))
                options.min_group_functions = wanted.at("minGroupFunctions").get<double>();
            if (wanted.contains("granularity"))
                options.granularity = modules::ModuleGranularity::Class;
        }
        const auto result = investigate_orphan_functions(context, options);
        LAPILLI_CHECK_EQ(result.has_value(), row.contains("result"));
        if (result) {
            LAPILLI_CHECK_EQ(lapilli::json::stringify(to_json(*result)),
                             lapilli::json::stringify(row.at("result")));
        } else {
            ++failures;
            LAPILLI_CHECK_EQ(result.error().message, row.at("error").get<std::string>());
            LAPILLI_CHECK(!to_string(result.error().code).empty());
        }
    }
    LAPILLI_CHECK_EQ(golden.at("cases").size(), 20U);
    LAPILLI_CHECK_EQ(failures, 6U);
}
} // namespace
} // namespace anatomia::domains::discovery
