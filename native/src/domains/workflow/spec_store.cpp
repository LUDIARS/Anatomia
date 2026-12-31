#include "domains/workflow/spec_store.hpp"

#include "common/js/text.hpp"
#include "domains/discovery/investigate_orphans.hpp"
#include "domains/workflow/support.hpp"

#include <lapilli/crypto.hpp>

#include <fstream>
#include <set>

namespace anatomia::domains {
namespace {
using workflow::failure;
using workflow::Names;
struct SpecFile {
    std::string relative;
    std::filesystem::path path;
    std::string content;
};
std::string bullets(const Names& values, std::string_view empty) {
    if (values.empty()) return "- " + std::string{empty};
    return "- " + workflow::joined(values, "\n- ");
}
WorkflowResult<Names> publish(const std::vector<SpecFile>& documents) {
    Names names;
    std::vector<std::filesystem::path> created;
    try {
        for (const auto& item : documents) {
            std::ofstream output{item.path, std::ios::out | std::ios::binary | std::ios::noreplace};
            if (!output) {
                const auto bytes = lapilli::fs::read_file_or_throw(item.path, 0x7fffffff);
                if (lapilli::text::sanitize_utf8(bytes) != item.content)
                    throw std::runtime_error("domain spec changed concurrently: " + item.relative);
                continue;
            }
            created.push_back(item.path);
            output.exceptions(std::ios::failbit | std::ios::badbit);
            output << item.content;
            output.close();
            names.push_back(item.relative);
        }
        return names;
    } catch (const std::exception& ex) {
        for (const auto& path : created) {
            std::error_code ignored;
            std::filesystem::remove(path, ignored);
        }
        return failure(ex.what(), WorkflowError::Io);
    }
}
} // namespace
WorkflowResult<std::string> approved_domain_spec_relative_path(std::string_view name) {
    try {
        const auto lower = js::to_lower(lapilli::text::js_trim(name));
        if (!lower) return failure(std::string{js::to_string(lower.error())});
        std::string slug;
        bool separator = false;
        for (const auto ch : *lower) {
            if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9')) {
                if (separator) slug += '-';
                slug += ch;
                separator = false;
            } else
                separator = !slug.empty();
        }
        if (slug.empty()) slug = lapilli::crypto::sha256_hex(name).substr(0, 8);
        return "spec/feature/domain-" + slug + ".md";
    } catch (const std::exception& ex) {
        return failure(ex.what(), WorkflowError::Digest);
    }
}
WorkflowResult<std::string> render_approved_domain_spec(
    const ApprovedOrphanDomainProposal& proposal) {
    const auto supplement = lapilli::text::js_trim(proposal.human_supplement);
    if (supplement.empty())
        return failure("humanSupplement is required for domain \"" + proposal.domain.name + "\"");
    const auto& spec = proposal.spec;
    Names lines{"# domain: " + spec.title,
                "",
                "## 目的",
                "",
                spec.purpose,
                "",
                "## 責務",
                "",
                bullets(spec.responsibilities, "要補足"),
                "",
                "## 範囲内",
                "",
                bullets(spec.in_scope, "要補足"),
                "",
                "## 範囲外",
                "",
                bullets(spec.out_of_scope, "要補足"),
                "",
                "## 依存と境界",
                "",
                bullets(spec.dependencies, "未特定"),
                "",
                "## 受入条件",
                "",
                bullets(spec.acceptance_criteria, "人間が補足する"),
                "",
                "## 実装 evidence",
                ""};
    for (const auto& fn : proposal.evidence)
        lines.push_back("- \x60" + fn.name + "\x60 — \x60" + fn.file + ":" +
                        std::to_string(fn.line) + "\x60 (end " + std::to_string(fn.end_line) + ")");
    const Names footer{"",
                       "## 仮定",
                       "",
                       bullets(spec.assumptions, "なし"),
                       "",
                       "## 未決質問",
                       "",
                       bullets(spec.open_questions, "なし"),
                       "",
                       "## 人間の補足",
                       "",
                       supplement,
                       "",
                       "## Provenance",
                       "",
                       "- proposal: \x60" + proposal.proposal_id + "\x60",
                       "- orphan group: \x60" + proposal.group_id + "\x60",
                       "- analysis snapshot: \x60" + proposal.snapshot_id + "\x60",
                       "- spec snapshot: \x60" + proposal.spec_snapshot_id + "\x60",
                       "- origin: orphan-group / human-approved",
                       ""};
    lines.insert(lines.end(), footer.begin(), footer.end());
    return workflow::joined(lines, "\n");
}
WorkflowResult<Names> save_approved_domain_specs(
    std::string_view root, std::span<const ApprovedOrphanDomainProposal> proposals) noexcept {
    try {
        std::vector<SpecFile> documents;
        for (const auto& item : proposals) {
            auto name = approved_domain_spec_relative_path(item.domain.name);
            if (!name) return Unexpected{name.error()};
            auto text = render_approved_domain_spec(item);
            if (!text) return Unexpected{text.error()};
            documents.push_back(
                {*name, lapilli::fs::from_utf8(workflow::join(root, *name)), std::move(*text)});
        }
        std::set<std::string> unique;
        for (const auto& file : documents)
            if (!unique.insert(file.relative).second)
                return failure("multiple approved domains resolve to " + file.relative +
                                   "; rename one explicitly",
                               WorkflowError::Conflict);
        for (const auto& file : documents) {
            std::error_code ec;
            const auto status = std::filesystem::status(file.path, ec);
            if (ec == std::errc::no_such_file_or_directory ||
                (!ec && !std::filesystem::exists(status)))
                continue;
            if (ec) return failure(ec.message(), WorkflowError::Io);
            const auto bytes = lapilli::fs::read_file_or_throw(file.path, 0x7fffffff);
            if (lapilli::text::sanitize_utf8(bytes) != file.content)
                return failure("refusing to overwrite existing domain spec " + file.relative +
                                   "; merge or rename it explicitly",
                               WorkflowError::Conflict);
        }
        std::filesystem::create_directories(lapilli::fs::from_utf8(root) / "spec/feature");
        return publish(documents);
    } catch (const std::exception& ex) {
        return failure(ex.what(), WorkflowError::Io);
    }
}
} // namespace anatomia::domains
