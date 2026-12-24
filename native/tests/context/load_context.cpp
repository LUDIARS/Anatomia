// Domain: static-anatomy
#include "load_context.hpp"

#include "decode.hpp"
#include "fields.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/json.hpp>

#include <new>
#include <stdexcept>

namespace anatomia::tests::context {
namespace detail {

project::ProjectProfile profile(const Json& value) {
    using project::GraphViewMode;
    using project::ProjectKind;
    return {.kind = choice<ProjectKind>(value.at("kind"), {{"generic", ProjectKind::Generic},
                                                           {"unity", ProjectKind::Unity}}),
            .default_graph_view = choice<GraphViewMode>(
                value.at("defaultGraphView"),
                {{"function", GraphViewMode::Function}, {"class", GraphViewMode::Class}})};
}

core::AnalysisScope scope(const Json& value) {
    return {.paths = optional(value, "paths", array_of(text)),
            .domains = optional(value, "domains", boolean),
            .spec = optional(value, "spec", boolean)};
}

core::SkippedFile skipped_file(const Json& value) {
    return {.file_path = text(value.at("filePath")), .reason = text(value.at("reason"))};
}

core::AnalysisContext context(const Json& value) {
    return {.repo_path = text(value.at("repoPath")),
            .graph = graph::InMemoryCodeGraph{code_graph(value.at("graph"))},
            .files = array_of(file_node)(value.at("files")),
            .functions = array_of(function_node)(value.at("functions")),
            .project_profile = optional(value, "projectProfile", profile),
            .spec_clauses = optional(value, "specClauses", array_of(clause)),
            .links = optional(value, "links", array_of(link)),
            .domains = optional(value, "domains", array_of(detection)),
            .policy_results = optional(value, "policyResults", array_of(detection)),
            .rules = optional(value, "rules", array_of(rule)),
            .skipped = optional(value, "skipped", array_of(skipped_file)),
            .semantic_linked = optional(value, "semanticLinked", boolean),
            .partial = optional(value, "partial", scope)};
}

} // namespace detail

// Preserve the distinction between malformed JSON, out-of-budget data and broken fields.
ContextResult parse_context(std::string_view bytes) noexcept {
    try {
        return detail::context(lapilli::json::parse_strict(bytes));
    } catch (const lapilli::json::JsonError& error) {
        using enum lapilli::json::JsonErrorKind;
        if (error.kind() == too_large || error.kind() == too_deep) {
            return Unexpected{ContextError::Limit};
        }
        return Unexpected{ContextError::InvalidJson};
    } catch (const Json::exception&) {
        return Unexpected{ContextError::InvalidContext};
    } catch (const std::invalid_argument&) {
        return Unexpected{ContextError::InvalidContext};
    } catch (const std::bad_alloc&) {
        return Unexpected{ContextError::Resource};
    } catch (...) {
        return Unexpected{ContextError::InvalidContext};
    }
}

ContextResult load_context(const std::filesystem::path& path) noexcept {
    try {
        const auto input = lapilli::fs::read_file(path, lapilli::json::JsonLimits{}.max_bytes);
        if (input.status == lapilli::fs::ReadStatus::too_large)
            return Unexpected{ContextError::Limit};
        if (input.status != lapilli::fs::ReadStatus::ok) return Unexpected{ContextError::Read};
        return parse_context(input.bytes);
    } catch (const std::bad_alloc&) {
        return Unexpected{ContextError::Resource};
    } catch (...) {
        return Unexpected{ContextError::Read};
    }
}

} // namespace anatomia::tests::context
