#include "knowledge/base/identity.hpp"

#include "common/js/text.hpp"

#include <lapilli/crypto.hpp>
#include <lapilli/text.hpp>

#include <array>
#include <exception>
#include <utility>

namespace anatomia::knowledge {
namespace {
using Result = Expected<std::string, IdentityError>;
using Kind = KnowledgeNodeKind;
constexpr std::string_view kAlphaNumeric = "abcdefghijklmnopqrstuvwxyz0123456789";
constexpr std::string_view kSafe = "abcdefghijklmnopqrstuvwxyz0123456789._~-";

std::string_view kind_prefix(Kind kind) {
    switch (kind) {
        case Kind::Domain: return "domain";
        case Kind::SpecDocument: return "spec";
        case Kind::SpecClause: return "spec-clause";
        case Kind::CodeSymbol: return "code";
        case Kind::ProgramDomain: return "program-domain";
        case Kind::Scene: return "scene";
        case Kind::SceneElement: return "scene-element";
        case Kind::EntryPoint: return "entry-point";
        case Kind::RefactoringProposal: return "refactoring-proposal";
    }
    return {};
}
Result validated_segment(std::string_view value, IdentityError error) {
    auto lower = js::to_lower(lapilli::text::js_trim(value));
    if (!lower) return Unexpected(IdentityError::NormalizationFailed);
    if (lower->empty() || !kAlphaNumeric.contains(lower->front()) ||
        lower->find_first_not_of(kSafe) != std::string::npos)
        return Unexpected(error);
    return std::move(*lower);
}
Result hashed_key(std::string_view label, std::string_view value) {
    auto readable = normalize_id_segment(value, label);
    if (!readable) return readable;
    try {
        return readable->substr(0, 48) + "-" + lapilli::crypto::sha256_hex(value).substr(0, 12);
    } catch (const std::exception&) {
        return Unexpected(IdentityError::DigestFailed);
    }
}
Result identify_entity(Kind kind, std::string_view project, std::string_view label,
                       std::string_view value) {
    const auto id = hashed_key(label, value);
    if (!id) return Unexpected(id.error());
    return stable_entity_id(kind, project, *id);
}
Result pair_id(Kind kind, std::string_view project, Result first, Result second) {
    if (!first) return Unexpected(first.error());
    if (!second) return Unexpected(second.error());
    return stable_entity_id(kind, project, *first + "/" + *second);
}
} // namespace
std::string_view to_string(IdentityError error) noexcept {
    switch (error) {
        case IdentityError::InvalidProjectId:
            return "projectId must be a lowercase stable-id segment";
        case IdentityError::InvalidNativeIdentity:
            return "nativeIdentity must be a lowercase stable-id segment";
        case IdentityError::InvalidEntityId: return "entityId is not typed";
        case IdentityError::EmptyAlias: return "alias must not be empty";
        case IdentityError::EmptyRevision: return "alias revision must not be empty";
        case IdentityError::DigestFailed: return "digest failed";
        case IdentityError::NormalizationFailed: return "normalization failed";
    }
    return {};
}
// Collapse invalid runs after compatibility normalization without folding literal hyphens.
Result normalize_id_segment(std::string_view value, std::string_view fallback) {
    const auto normalized = js::normalize_nfkc(value);
    if (!normalized) return Unexpected(IdentityError::NormalizationFailed);
    const auto lower = js::to_lower(*normalized);
    if (!lower) return Unexpected(IdentityError::NormalizationFailed);
    std::string result;
    bool invalid = false;
    for (const char ch : *lower) {
        if (result.empty() && !kAlphaNumeric.contains(ch)) continue;
        if (kSafe.contains(ch))
            result += ch;
        else if (!invalid)
            result += '-';
        invalid = !kSafe.contains(ch);
    }
    while (result.ends_with('-')) result.pop_back();
    if (result.empty()) result = fallback;
    return result;
}
Result stable_entity_id(Kind kind, std::string_view project_id, std::string_view native_identity) {
    const auto project = validated_segment(project_id, IdentityError::InvalidProjectId);
    if (!project) return Unexpected(project.error());
    std::string result = std::string(kind_prefix(kind)) + ":" + *project;
    for (const auto& piece : lapilli::text::js_split(native_identity, "/")) {
        const auto id = validated_segment(piece, IdentityError::InvalidNativeIdentity);
        if (!id) return Unexpected(id.error());
        result += "/" + *id;
    }
    return result;
}
Result provisional_entity_id(Kind kind, std::string_view project_id,
                             std::string_view structural_identity) {
    try {
        auto result = stable_entity_id(
            kind, project_id,
            "provisional-" + lapilli::crypto::sha256_hex(structural_identity).substr(0, 24));
        if (result) *result += "?provisional=1";
        return result;
    } catch (const std::exception&) {
        return Unexpected(IdentityError::DigestFailed);
    }
}
Result domain_entity_id(std::string_view project_id, std::string_view immutable_key) {
    return identify_entity(Kind::Domain, project_id, "domain", immutable_key);
}
Result spec_document_entity_id(std::string_view project_id, std::string_view immutable_key) {
    return identify_entity(Kind::SpecDocument, project_id, "spec", immutable_key);
}
Result spec_clause_entity_id(std::string_view project_id, std::string_view immutable_key) {
    return identify_entity(Kind::SpecClause, project_id, "clause", immutable_key);
}
Result code_symbol_entity_id(std::string_view project_id, std::string_view language,
                             std::string_view qualified_symbol, std::string_view source_identity) {
    return pair_id(
        Kind::CodeSymbol, project_id, hashed_key("language", language),
        hashed_key("symbol", std::string(qualified_symbol) + "\n" + std::string(source_identity)));
}
Result program_domain_entity_id(std::string_view project_id, std::string_view immutable_key) {
    return identify_entity(Kind::ProgramDomain, project_id, "program-domain", immutable_key);
}
Result entry_point_entity_id(std::string_view project_id, std::string_view immutable_key) {
    return identify_entity(Kind::EntryPoint, project_id, "entry-point", immutable_key);
}
Result scene_entity_id(std::string_view project_id, std::string_view native_identity) {
    return identify_entity(Kind::Scene, project_id, "scene", native_identity);
}
Result scene_element_entity_id(std::string_view project_id, std::string_view scene_id,
                               std::string_view native_identity) {
    return pair_id(Kind::SceneElement, project_id, hashed_key("scene", scene_id),
                   hashed_key("element", native_identity));
}
bool is_provisional_entity_id(std::string_view id) noexcept {
    return id.ends_with("?provisional=1");
}
Expected<EntityAlias, IdentityError> entity_alias(std::string_view entity_id,
                                                  std::string_view alias,
                                                  std::string_view revision) {
    if (!entity_id.contains(':')) return Unexpected(IdentityError::InvalidEntityId);
    EntityAlias result{std::string(entity_id), lapilli::text::js_trim(alias),
                       lapilli::text::js_trim(revision)};
    if (result.alias.empty()) return Unexpected(IdentityError::EmptyAlias);
    if (result.revision.empty()) return Unexpected(IdentityError::EmptyRevision);
    return result;
}
} // namespace anatomia::knowledge
