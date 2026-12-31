#include "web/flow_input.hpp"

#include "common/js/regex.hpp"
#include "domains/authoring/document.hpp"
#include "domains/discovery/investigate_orphans.hpp"

#include <lapilli/js_math.hpp>
#include <lapilli/text.hpp>

#include <algorithm>
#include <limits>
#include <set>
#include <utility>

namespace anatomia::web {
namespace {
using lapilli::Json;

std::string indexed(std::string_view name, std::size_t index) {
    return std::string(name) + "[" + std::to_string(index) + "]";
}

std::string trimmed(const Json* value) {
    return value && value->is_string() ? lapilli::text::js_trim(value->get<std::string>())
                                       : std::string{};
}

// Number(value) for a JSON value. An array converts through its joined text.
double to_number(const Json& value) {
    if (value.is_number()) return lapilli::json::js_number_value(value);
    if (value.is_boolean()) return value.get<bool>() ? 1 : 0;
    if (value.is_object()) return std::numeric_limits<double>::quiet_NaN();
    return lapilli::js_math::js_to_number(domains::authoring::text_value(value));
}
} // namespace

const Json* body_member(const Json& body, std::string_view name) {
    if (!body.is_object()) return nullptr;
    const auto found = body.find(name);
    return found == body.end() ? nullptr : &*found;
}

void BodyReader::fail(std::string message) {
    if (!error_) error_ = std::move(message);
}

std::string BodyReader::required(const Json* value, std::string_view name) {
    auto text = trimmed(value);
    if (text.empty()) fail(std::string(name) + " is required");
    return text;
}

std::vector<std::string> BodyReader::strings(const Json* value, std::string_view name) {
    if (failed()) return {};
    if (!value || !value->is_array()) {
        fail(std::string(name) + " must be an array");
        return {};
    }
    std::vector<std::string> result;
    for (std::size_t i = 0; i < value->size(); ++i) {
        result.push_back(trimmed(&value->at(i)));
        if (result.back().empty()) fail(indexed(name, i) + " must be a non-empty string");
    }
    return result;
}

std::vector<std::string> BodyReader::optional_strings(const Json* value, std::string_view name) {
    if (!value || value->is_null()) return {};
    return strings(value, name);
}

double BodyReader::group_size(const Json* value, double fallback) {
    if (!value || value->is_null() || (value->is_string() && value->get<std::string>().empty()))
        return fallback;
    const auto number = to_number(*value);
    if (!lapilli::js_math::js_is_integer(number) || number < 1)
        fail("minGroupFunctions must be a positive integer");
    return number;
}

bool BodyReader::object(const Json* value, std::string_view name) {
    if (failed()) return false;
    if (value && value->is_object()) return true;
    fail(std::string(name) + " must be an object");
    return false;
}

domains::DomainDraft BodyReader::draft(const Json* value, const std::string& name) {
    domains::DomainDraft result;
    if (!object(value, name)) return result;
    const auto member = [&](std::string_view key) { return body_member(*value, key); };
    result.path_patterns = optional_strings(member("pathPatterns"), name + ".pathPatterns");
    result.name_patterns = optional_strings(member("namePatterns"), name + ".namePatterns");
    for (const auto* patterns : {&result.path_patterns, &result.name_patterns})
        for (const auto& pattern : *patterns)
            if (!failed() && !js::Regex::compile(pattern))
                fail(name + " contains invalid regex \"" + pattern + "\"");
    result.name = required(member("name"), name + ".name");
    result.description = required(member("description"), name + ".description");
    result.spec_refs = optional_strings(member("specRefs"), name + ".specRefs");
    result.mechanics = optional_strings(member("mechanics"), name + ".mechanics");
    result.rationale = trimmed(member("rationale"));
    return result;
}

std::vector<domains::DomainDraft> BodyReader::drafts(const Json* value) {
    if (!value || !value->is_array()) {
        fail("drafts must be an array");
        return {};
    }
    std::vector<domains::DomainDraft> result;
    for (std::size_t i = 0; i < value->size(); ++i)
        result.push_back(draft(&value->at(i), indexed("drafts", i)));
    std::set<std::string_view> names;
    for (const auto& item : result)
        if (!failed() && !names.insert(item.name).second)
            fail("duplicate domain draft name \"" + item.name + "\"");
    return result;
}

std::vector<std::string> BodyReader::override_names(const Json* value) {
    auto names = strings(value, "overrideNames");
    if (!failed() && std::set<std::string_view>(names.begin(), names.end()).size() != names.size())
        fail("overrideNames must not contain duplicates");
    return names;
}

std::size_t BodyReader::position(const Json* value, std::string_view name) {
    const auto number = value && value->is_number() ? lapilli::json::js_number_value(*value) : 0;
    // Positions beyond 2^53 cannot name a line of an analyzed file.
    if (lapilli::js_math::js_is_safe_integer(number) && number >= 1)
        return static_cast<std::size_t>(number);
    fail(std::string(name) + " must be a positive integer");
    return 0;
}

domains::discovery::OrphanFunctionLocation BodyReader::location(const Json& value,
                                                                const std::string& name) {
    domains::discovery::OrphanFunctionLocation result;
    if (!object(&value, name)) return result;
    const auto member = [&](std::string_view key) { return body_member(value, key); };
    result.line = position(member("line"), name + ".line");
    result.end_line = position(member("endLine"), name + ".endLine");
    const auto* type = member("enclosingType");
    if (!type)
        fail(name + ".enclosingType must be a string or null");
    else if (!type->is_null())
        result.enclosing_type = required(type, name + ".enclosingType");
    result.anchor.value = required(member("anchor"), name + ".anchor");
    result.name = required(member("name"), name + ".name");
    result.signature = required(member("signature"), name + ".signature");
    result.signature_shape = required(member("signatureShape"), name + ".signatureShape");
    result.file = required(member("file"), name + ".file");
    std::ranges::replace(result.file, '\\', '/');
    return result;
}

domains::ApprovedOrphanDomainProposal BodyReader::proposal(const Json& value,
                                                           const std::string& name) {
    domains::ApprovedOrphanDomainProposal result;
    if (!object(&value, name)) return result;
    const auto member = [&](std::string_view key) { return body_member(value, key); };
    result.human_supplement = required(member("humanSupplement"), name + ".humanSupplement");
    if (!object(member("spec"), name + ".spec")) return result;
    const auto& spec = *member("spec");
    const auto* evidence = member("evidence");
    if (!evidence || !evidence->is_array()) {
        fail(name + ".evidence must be an array");
        return result;
    }
    for (std::size_t i = 0; i < evidence->size(); ++i)
        result.evidence.push_back(location(evidence->at(i), indexed(name + ".evidence", i)));
    result.proposal_id = required(member("proposalId"), name + ".proposalId");
    result.snapshot_id = required(member("snapshotId"), name + ".snapshotId");
    result.spec_snapshot_id = required(member("specSnapshotId"), name + ".specSnapshotId");
    result.group_id = required(member("groupId"), name + ".groupId");
    result.domain = draft(member("domain"), name + ".domain");
    const auto list = [&](std::string_view key) {
        return optional_strings(body_member(spec, key), name + ".spec." + std::string(key));
    };
    result.spec.title = required(body_member(spec, "title"), name + ".spec.title");
    result.spec.purpose = required(body_member(spec, "purpose"), name + ".spec.purpose");
    result.spec.responsibilities = list("responsibilities");
    result.spec.in_scope = list("inScope");
    result.spec.out_of_scope = list("outOfScope");
    result.spec.dependencies = list("dependencies");
    result.spec.acceptance_criteria = list("acceptanceCriteria");
    result.spec.assumptions = list("assumptions");
    result.spec.open_questions = list("openQuestions");
    return result;
}

std::vector<domains::ApprovedOrphanDomainProposal> BodyReader::proposals(const Json* value) {
    if (!value || !value->is_array()) {
        fail("proposals must be an array");
        return {};
    }
    std::vector<domains::ApprovedOrphanDomainProposal> result;
    for (std::size_t i = 0; i < value->size(); ++i)
        result.push_back(proposal(value->at(i), indexed("proposals", i)));
    return result;
}

} // namespace anatomia::web
