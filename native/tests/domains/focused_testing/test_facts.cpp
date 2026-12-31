#include "core/analyze.hpp"
#include "domains/focused_testing/focused_testing.hpp"

#include <lapilli/json.hpp>
#include <lapilli/test/check.hpp>

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <utility>

namespace anatomia::domains::focused_testing {
namespace {

constexpr std::array<std::string_view, 4> kPriorities{"critical", "high", "medium", "low"};
constexpr std::array<std::string_view, 6> kRisks{
    "boundary", "memory_safety", "authorization", "state_transition", "concurrency", "contract"};

Json fixture() {
    std::ifstream stream("focused.json", std::ios::binary);
    LAPILLI_CHECK(stream.good());
    return lapilli::json::parse(std::string(std::istreambuf_iterator<char>{stream}, {}));
}

// Retain separate type declarations for the same enclosing type.
void populate_files(core::AnalysisContext& ctx, const Json& input) {
    for (const auto& row : input.at("files")) {
        auto& types = ctx.files.emplace_back().types.emplace();
        for (const auto& declaration : row.at("types")) {
            auto& type = types.emplace_back();
            type.name = declaration.at("name").get<std::string>();
            auto& fields = type.fields.emplace();
            for (const auto& field : declaration.at("fields")) {
                auto& item = fields.emplace_back();
                item.name = field.at("name").get<std::string>();
                if (!field.at("type").is_null()) item.type = field.at("type").get<std::string>();
            }
        }
    }
}

// Recreate optional fields and null identities from the recorded analysis input.
void populate_functions(core::AnalysisContext& ctx, const Json& input) {
    for (const auto& row : input.at("functions")) {
        auto& fn = ctx.functions.emplace_back();
        if (!row.at("id").is_null()) fn.id = AnchorId{row.at("id")};
        fn.name = row.at("name").get<std::string>();
        fn.signature = row.at("signature").get<std::string>();
        fn.source_range.file_path = row.at("sourceRange").at("filePath").get<std::string>();
        fn.source_range.start.line = row.at("sourceRange").at("start").at("line");
        if (row.contains("enclosingType"))
            fn.enclosing_type = row.at("enclosingType").get<std::string>();
        if (row.contains("bodyAst")) {
            auto body = std::make_shared<AstNode>();
            body->text = row.at("bodyAst").at("text").get<std::string>();
            fn.body_ast = std::move(body);
        }
        auto& params = fn.params.emplace();
        for (const auto& param : row.at("params")) {
            auto& item = params.emplace_back();
            item.name = param.at("name").get<std::string>();
            if (!param.at("type").is_null()) item.type = param.at("type").get<std::string>();
        }
    }
}

void populate(core::AnalysisContext& ctx, const Json& input) {
    ctx.repo_path = input.at("repoPath").get<std::string>();
    populate_files(ctx, input);
    populate_functions(ctx, input);
    auto& domains = ctx.domains.emplace();
    for (const auto& row : input.at("domains")) {
        auto& domain = domains.emplace_back();
        domain.domain = row.at("domain").get<std::string>();
        for (const auto& id : row.at("implementors")) domain.implementors.push_back({id});
    }
}

template <typename Enum, std::size_t Count>
Enum lookup(const std::array<std::string_view, Count>& names, const Json& value) {
    const auto found = std::ranges::find(names, value.get<std::string>());
    LAPILLI_CHECK(found != names.end());
    return static_cast<Enum>(found - names.begin());
}

DomainFocusPolicy policy(const Json& input) {
    DomainFocusPolicy result;
    result.domain = input.at("domain").get<std::string>();
    result.priority = lookup<FocusPriority>(kPriorities, input.at("priority"));
    for (const auto& risk : input.at("risks"))
        result.risks.push_back(lookup<FocusRisk>(kRisks, risk));
    for (const auto& variable : input.at("variables")) {
        result.variables.push_back(
            {variable.at("pattern"), lookup<FocusPriority>(kPriorities, variable.at("priority"))});
    }
    if (input.contains("rationale")) result.rationale = input.at("rationale").get<std::string>();
    return result;
}

Json risks(const std::vector<FocusRisk>& values) {
    Json rows = Json::array();
    for (const auto risk : values) rows.push_back(kRisks.at(static_cast<std::size_t>(risk)));
    return rows;
}

// Project target and variable order including the distinction between absent and empty types.
Json targets(const FocusedDomainFact& domain) {
    Json rows = Json::array();
    for (const auto& target : domain.targets) {
        Json variables = Json::array();
        for (const auto& variable : target.variables) {
            Json item{{"name", variable.name},
                      {"kind",
                       variable.kind == FocusedVariableFact::Kind::Field ? "field" : "parameter"}};
            if (variable.type) item["type"] = *variable.type;
            item["priority"] = kPriorities.at(static_cast<std::size_t>(variable.priority));
            variables.push_back(item);
        }
        rows.push_back({{"symbol", target.symbol},
                        {"file", target.file},
                        {"line", target.line},
                        {"variables", variables}});
    }
    return rows;
}

constexpr auto kFacts = "Node ordering, priority, duplicate fields, explicit and inferred risks";
LAPILLI_TEST(kFacts) {
    const auto data = fixture();
    core::AnalysisContext ctx;
    populate(ctx, data.at("ctx"));
    std::vector<DomainFocusPolicy> policies;
    for (const auto& row : data.at("policies")) policies.push_back(policy(row));
    const auto facts = build_focused_testing_facts(ctx, policies);
    LAPILLI_CHECK(facts);
    Json rows = Json::array();
    for (const auto& domain : facts->domains) {
        Json row{{"domain", domain.domain},
                 {"priority", kPriorities.at(static_cast<std::size_t>(domain.priority))},
                 {"risks", risks(domain.risks)}};
        if (domain.inferred_risks) row["inferredRisks"] = risks(*domain.inferred_risks);
        if (domain.rationale) row["rationale"] = *domain.rationale;
        row["targets"] = targets(domain);
        rows.push_back(row);
    }
    const Json result{{"source", FocusedTestingFacts::kSource}, {"domains", rows}};
    LAPILLI_CHECK_EQ(lapilli::json::stringify(result), lapilli::json::stringify(data.at("facts")));
    LAPILLI_CHECK(build_focused_testing_facts(ctx, {}).value().domains.empty());
}

constexpr auto kMessages =
    "Node diagnostics for missing domains, implementors and variable matches";
LAPILLI_TEST(kMessages) {
    const auto data = fixture();
    core::AnalysisContext ctx;
    populate(ctx, data.at("ctx"));
    const std::array codes{FocusedTestingError::DomainNotFound, FocusedTestingError::NoImplementors,
                           FocusedTestingError::NoVariableMatches};
    std::size_t index = 0;
    for (const auto& row : data.at("failures")) {
        const auto result = build_focused_testing_facts(ctx, std::array{policy(row.at(0))});
        LAPILLI_CHECK(!result && result.error().code == codes.at(index++));
        LAPILLI_CHECK_EQ(result.error().message, row.at(1).get<std::string>());
        LAPILLI_CHECK(!to_string(result.error().code).empty());
    }
    LAPILLI_CHECK_EQ(index, codes.size());
}

} // namespace
} // namespace anatomia::domains::focused_testing
