#include "knowledge/domain/domain_okf.hpp"

#include "knowledge/persistence.hpp"
#include "knowledge/projection_text.hpp"

#include <algorithm>
#include <bit>

namespace anatomia::knowledge {
namespace {
std::string okf_list(const std::vector<std::string>& values) {
    if (values.empty()) return "[]\n";
    std::string result;
    for (const auto& item : values) result += "- " + detail::yaml_string(item) + "\n";
    return result;
}

std::string normalize_lines(std::string_view input) {
    std::string output;
    bool carriage = false;
    for (const auto c : input) {
        if (!carriage || c != '\n') output += c == '\r' ? '\n' : c;
        carriage = c == '\r';
    }
    return output;
}
} // namespace

KnowledgeResult<std::string> content_hash(std::string_view content) {
    try {
        return detail::sha256_digest(content);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Digest, ex.what());
    }
}

KnowledgeResult<std::string> content_hash(std::span<const std::byte> content) {
    if (content.empty()) return content_hash(std::string_view{});
    std::string bytes(content.size(), '\0');
    std::ranges::transform(content, bytes.begin(),
                           [](auto item) { return std::bit_cast<char>(item); });
    return content_hash(bytes);
}

KnowledgeResult<std::string> render_domain_okf(const ApprovedDomain& domain,
                                               std::span<const DomainHierarchyEdge> hierarchy,
                                               std::string_view service) {
    try {
        using detail::yaml_string;
        const auto parent = std::ranges::find(hierarchy, domain.id, &DomainHierarchyEdge::child_id);
        std::string text = "---\ntype: data\ntitle: " + yaml_string(domain.name) +
                           "\nservice: " + yaml_string(service);
        text +=
            "\nstatus: implemented\nx-anatomia:\n  kind: domain\n  id: " + yaml_string(domain.id);
        text += domain.assignable ? "\n  assignable: true" : "\n  assignable: false";
        if (domain.ux_critical)
            text += *domain.ux_critical ? "\n  ux-critical: true" : "\n  ux-critical: false";
        if (parent != hierarchy.end() && !parent->parent_id.empty())
            text += "\n  parent-id: " + yaml_string(parent->parent_id);
        text += "\n---\n\n# " + domain.name + "\n\n## Purpose\n\n" + domain.purpose;
        text += "\n\n## Responsibilities\n\n" + okf_list(domain.responsibilities);
        text += "\n## Boundary\n\n### In scope\n\n" + okf_list(domain.boundary.in_scope);
        text += "\n### Out of scope\n\n" + okf_list(domain.boundary.out_of_scope);
        return normalize_lines(text);
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Projection, ex.what());
    }
}

KnowledgeResult<std::string> domain_okf_file_name(std::string_view domain_id) {
    try {
        return detail::okf_file_name(domain_id, "domain");
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Digest, ex.what());
    }
}
} // namespace anatomia::knowledge
