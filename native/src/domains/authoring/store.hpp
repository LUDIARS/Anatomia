// Domain: domain-modeling
#pragma once

#include "domains/authoring/error.hpp"
#include "domains/authoring/types.hpp"

#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace anatomia::domains {

// Allow tolerant discovery to skip invalid documents only when explicitly requested.
struct LoadEditableDomainsOptions {
    bool skip_invalid = false;
};

// Locate the committed ontology beneath the repository root.
[[nodiscard]] std::string domains_dir(std::string_view repo_root);
// Combine a readable slug and name hash to distinguish similar domain names.
[[nodiscard]] AuthoringResult<std::string> domain_file_name(std::string_view name);
// Convert a draft's membership patterns and references to an editable document.
[[nodiscard]] AuthoringResult<EditableDomainDef> draft_to_editable_def(const DomainDraft& draft);
// List candidate documents in stable order. A missing directory has no documents.
[[nodiscard]] AuthoringResult<std::vector<std::string>> editable_domain_document_paths(
    std::string_view dir) noexcept;
// Load definitions from individual objects and arrays under the selected directory.
[[nodiscard]] AuthoringResult<std::vector<EditableDomainDef>> load_editable_domains(
    std::string_view dir,
    LoadEditableDomainsOptions options = LoadEditableDomainsOptions{}) noexcept;
// Filter preset rules whose regular expressions fail validation.
[[nodiscard]] AuthoringResult<EditableDomainDef> with_valid_regex_rules(
    const EditableDomainDef& def);
// Write one named definition and return its destination.
[[nodiscard]] AuthoringResult<std::string> save_editable_domain(
    std::string_view dir, const EditableDomainDef& input) noexcept;
// Update matching documents in place, retaining unrelated definitions and array structure.
[[nodiscard]] AuthoringResult<std::vector<std::string>> save_editable_domains(
    std::string_view dir, std::span<const EditableDomainDef> defs) noexcept;
// Extract the ontology fields consumed by analysis from an editing record.
[[nodiscard]] AuthoringResult<DomainDef> to_domain_def(const EditableDomainDef& def);

} // namespace anatomia::domains
