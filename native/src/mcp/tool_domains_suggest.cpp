// @spec domains サブコマンド
#include "domains/authoring/json.hpp"
#include "domains/authoring/suggest.hpp"
#include "project/model.hpp"
#include "project/query_adapters.hpp"

namespace anatomia::mcp {
Result tool_domains_suggest(const ToolContext& source, const Json& args) {
    domains::SuggestOptions options;
    options.model = [] { return project::detail::draft_model(true); };
    if (args.is_object() && args.contains("noLlm")) {
        if (!args.at("noLlm").is_boolean()) return Unexpected{Error{"noLlm must be a boolean"}};
        options.no_llm = args.at("noLlm").get<bool>();
    }
    if (args.is_object() && args.contains("only")) {
        const auto& only = args.at("only");
        if (!only.is_array()) return Unexpected{Error{"only must be an array of strings"}};
        for (const auto& name : only) {
            if (!name.is_string()) return Unexpected{Error{"only must be an array of strings"}};
            options.only.push_back(name.get<std::string>());
        }
    }
    return detail::with_analysis(source, args, [&](const core::AnalysisContext& ctx) -> Result {
        domains::DraftInputs inputs{ctx.spec_clauses.value_or(std::vector<SpecClause>{}), {}};
        for (const auto& file : ctx.files) inputs.file_paths.push_back(file.path);
        const auto drafts = domains::suggest_domain_drafts(inputs, options);
        if (!drafts) return Unexpected{Error{drafts.error().message}};
        return Json{{"drafts", domains::encode(*drafts)}};
    });
}
} // namespace anatomia::mcp
