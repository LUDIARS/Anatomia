#include "domains/authoring/draft.hpp"

#include "cache/store.hpp"
#include "common/js/regex.hpp"
#include "domains/authoring/document.hpp"
#include "domains/core/assignment.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <stdexcept>

namespace anatomia::domains {
namespace {
using Names = std::vector<std::string>;
using Drafts = std::vector<DomainDraft>;
using lapilli::text::js_trim;
using lapilli::text::JsLess;
} // namespace
namespace authoring {
std::string excerpt(const std::string& value, long long limit) {
    auto regex = js::Regex::compile(R"(\s+)", "g");
    if (!regex) throw std::runtime_error(regex.error().message);
    const auto normalized = regex->replace(value, " ");
    if (!normalized) throw std::runtime_error(normalized.error().message);
    return lapilli::text::js_slice(js_trim(lapilli::text::to_utf8(*normalized)), 0, limit);
}
std::string text_value(const Json& item) {
    if (item.is_string()) return item.get<std::string>();
    if (item.is_object()) return "[object Object]";
    if (!item.is_array()) return lapilli::json::stringify(item);
    std::string result;
    for (std::size_t i = 0; i < item.size(); ++i) {
        if (i) result += ',';
        if (!item.at(i).is_null()) result += text_value(item.at(i));
    }
    return result;
}
} // namespace authoring
namespace {
using authoring::excerpt;
using authoring::text_value;
Names as_strings(const Json& row, std::string_view name) {
    Names strings;
    if (!row.contains(name)) return strings;
    const auto& item = row.at(name);
    if (item.is_array())
        for (const auto& value : item) strings.push_back(text_value(value));
    if (item.is_string() && !js_trim(text_value(item)).empty()) strings.push_back(text_value(item));
    return strings;
}
std::string string_field(const Json& row, std::string_view key) {
    return row.contains(key) && row.at(key).is_string() ? row.at(key).get<std::string>() : "";
}
AuthoringResult<Drafts> decoded_drafts(const Json& rows, bool cached) {
    Drafts drafts;
    for (const auto& row : rows) {
        const auto raw = string_field(row, "name");
        const auto name = js_trim(raw);
        if (!cached && name.empty()) continue;
        const auto valid = assert_domain_definition_name(raw);
        if (!valid) return authoring::failure(AuthoringError::InvalidName, valid.error().message);
        drafts.push_back({cached ? raw : name, string_field(row, "description"),
                          as_strings(row, "pathPatterns"), as_strings(row, "namePatterns"),
                          as_strings(row, "specRefs"), as_strings(row, "mechanics"),
                          string_field(row, "rationale")});
    }
    if (!cached) std::ranges::sort(drafts, JsLess{}, &DomainDraft::name);
    return drafts;
}
Json encoded_drafts(const Drafts& drafts) {
    auto rows = Json::array();
    for (const auto& d : drafts)
        rows.push_back({{"name", d.name},
                        {"description", d.description},
                        {"pathPatterns", d.path_patterns},
                        {"namePatterns", d.name_patterns},
                        {"specRefs", d.spec_refs},
                        {"mechanics", d.mechanics},
                        {"rationale", d.rationale}});
    return rows;
}
std::string content_key(const DraftInputs& inputs) {
    std::vector<std::pair<std::string, Json>> ordered;
    for (const auto& c : inputs.spec_clauses) {
        const auto text = excerpt(c.text);
        ordered.emplace_back(
            c.source_file + '\0' + c.heading + '\0' + text,
            Json{{"sourceFile", c.source_file}, {"heading", c.heading}, {"text", text}});
    }
    std::ranges::stable_sort(ordered, JsLess{}, [](const auto& pair) { return pair.first; });
    auto clauses = Json::array();
    for (auto& [key, row] : ordered) clauses.push_back(std::move(row));
    Names dirs;
    for (const auto& dir : build_module_map(inputs.file_paths))
        dirs.push_back(dir.dir + ":" + std::to_string(dir.files));
    return lapilli::crypto::sha256_hex(
        lapilli::json::stringify(Json{{"clauses", clauses}, {"dirs", dirs}}));
}
} // namespace
std::vector<ModuleFileCount> build_module_map(std::span<const std::string> paths) {
    std::map<std::string, std::size_t, JsLess> counts;
    for (auto path : paths) {
        std::ranges::replace(path, '\\', '/');
        const auto split = path.rfind('/');
        ++counts[split == std::string::npos ? "." : path.substr(0, split)];
    }
    std::vector<ModuleFileCount> result;
    for (const auto& [path, count] : counts) result.push_back({path, count});
    std::ranges::stable_sort(result, std::greater<>{}, &ModuleFileCount::files);
    if (result.size() > 40) result.resize(40);
    return result;
}
std::string assemble_draft_prompt(const DraftInputs& inputs) {
    std::string prompt =
        R"(You are seeding Anatomia's domain ontology from a project's spec. Propose a
COARSE set of domains (a human will refine them). A domain is a semantic
grouping of code; it MAY or MAY NOT involve game mechanics; scene/runtime
state is NOT a domain (omit it). Keep it coarse — favour ~5–15 domains.

SPEC CLAUSES:)";
    auto clauses = inputs.spec_clauses;
    std::ranges::stable_sort(clauses, JsLess{}, [](const auto& c) {
        return c.source_file + '\0' + c.heading + '\0' + c.id;
    });
    if (clauses.size() > 80) clauses.resize(80);
    for (const auto& c : clauses) {
        prompt += "\n  - " + c.heading + " [" + c.id + "] (" + c.source_file + ")";
        const auto text = excerpt(c.text);
        if (!text.empty()) prompt += "\n    " + text;
    }
    prompt += "\n\nMODULE MAP (directory → #files):";
    for (const auto& m : build_module_map(inputs.file_paths))
        prompt += "\n  - " + m.dir + " (" + std::to_string(m.files) + ")";
    prompt += R"(

Return a JSON array. Each element:
  { name: string,
    description: string,
    pathPatterns: string[]   (regex on source paths, e.g. "/combat/"),
    namePatterns: string[]   (regex on function names),
    specRefs: string[]       (spec headings this domain ties to),
    mechanics: string[]      (game mechanics involved; [] if none),
    rationale: string }
Use module-map directories for pathPatterns where a domain maps to a directory.
The name "unassigned" is reserved for missing ownership; never propose it as a domain.)";
    return prompt;
}
AuthoringResult<Drafts> parse_drafts(std::string_view text) noexcept {
    try {
        const auto start = text.find('[');
        const auto end = text.rfind(']');
        if (start == std::string_view::npos || end == std::string_view::npos || end <= start)
            return Drafts{};
        const auto rows = lapilli::json::try_parse(text.substr(start, end - start + 1));
        if (!rows || !rows->is_array()) return Drafts{};
        return decoded_drafts(*rows, false);
    } catch (const std::exception& error) {
        return authoring::failure(AuthoringError::InvalidInput, error.what());
    }
}
AuthoringResult<Drafts> synthesize_domain_drafts(const DraftInputs& inputs,
                                                 const DraftCompletion& llm, DraftCache* store,
                                                 std::string_view model_id) {
    try {
        const auto key = cache::versioned_key(content_key(inputs), model_id, kDraftPromptVersion);
        if (store)
            if (const auto hit = store->get(key); hit && hit->is_array())
                return decoded_drafts(*hit, true);
        const auto text = llm(assemble_draft_prompt(inputs));
        if (!text) return authoring::failure(AuthoringError::Model, text.error().message);
        auto drafts = parse_drafts(*text);
        if (!drafts) return Unexpected{drafts.error()};
        if (store) {
            const auto saved = store->set(key, encoded_drafts(*drafts));
            if (!saved) return authoring::failure(AuthoringError::Cache, saved.error());
        }
        return drafts;
    } catch (const std::exception& error) {
        return authoring::failure(AuthoringError::Model, error.what());
    }
}
std::vector<DomainDraft> seed_drafts_from_structure(const DraftInputs& inputs) {
    std::map<std::string, std::vector<const SpecClause*>, JsLess> groups;
    for (const auto& c : inputs.spec_clauses) {
        const auto top = js_trim(c.heading.substr(0, c.heading.find('/')));
        groups[top.empty() ? c.heading : top].push_back(&c);
    }
    Drafts result;
    for (const auto& [name, clauses] : groups) {
        const auto status = assert_domain_definition_name(name);
        if (!status) throw std::invalid_argument(status.error().message);
        std::set<std::string, JsLess> headings;
        for (const auto* clause : clauses) headings.insert(clause->heading);
        result.push_back({name,
                          excerpt(clauses.front()->text, 160),
                          {},
                          {},
                          {headings.begin(), headings.end()},
                          {},
                          "seeded from spec heading (deterministic, no LLM) — fill membership "
                          "patterns by hand"});
    }
    return result;
}
} // namespace anatomia::domains
