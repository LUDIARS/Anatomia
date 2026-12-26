#include "knowledge/migration/apply.hpp"

#include "common/js/text.hpp"
#include "integral/scene.hpp"
#include "knowledge/domain/gates.hpp"
#include "knowledge/migration/inventory.hpp"
#include "knowledge/migration/plan.hpp"
#include "knowledge/sync.hpp"

#include <lapilli/fs.hpp>
#include <lapilli/text.hpp>

namespace anatomia::knowledge {
namespace {
namespace fs = std::filesystem;
using lapilli::fs::from_utf8;
using lapilli::fs::to_utf8;
using Failure = KnowledgeError;
using Writes = std::vector<SemanticOkfWrite>;
using Request = LegacyMigrationApplyView;
bool same_path(const fs::path& first, const fs::path& second) {
#ifdef _WIN32
    const auto a = js::to_lower(to_utf8(first));
    const auto b = js::to_lower(to_utf8(second));
    return a && b && *a == *b;
#else
    return first == second;
#endif
}
bool outside(const fs::path& relative) {
    return relative.empty() || relative.is_absolute() || to_utf8(relative).starts_with("..");
}
KnowledgeStatus prepare(const fs::path& root, const fs::path& real_root, const fs::path& target) {
    if (fs::is_symlink(fs::symlink_status(target)))
        return detail::knowledge_failure(Failure::InvalidInput,
                                         "legacy migration refuses symbolic link target");
    const auto directory = target.parent_path();
    const auto relative = directory.lexically_relative(root);
    if (outside(relative))
        return detail::knowledge_failure(Failure::InvalidInput,
                                         "legacy migration target escapes knowledge write root");
    auto current = root;
    for (const auto& child : relative) {
        if (child == ".") continue;
        current /= child;
        if (fs::is_symlink(fs::symlink_status(current)))
            return detail::knowledge_failure(Failure::InvalidInput,
                                             "legacy migration refuses symbolic link directory");
        fs::create_directory(current);
    }
    const auto expected = relative == "." ? real_root : (real_root / relative).lexically_normal();
    if (!same_path(fs::canonical(directory), expected))
        return detail::knowledge_failure(Failure::InvalidInput,
                                         "legacy migration refuses symbolic link directory");
    return std::monostate{};
}
KnowledgeResult<Writes> prepare_files(const Request& input, const LegacyMigrationPlan& plan) {
    const auto root = fs::absolute(from_utf8(input.write_root)).lexically_normal();
    Writes writes;
    for (const auto& item : plan.annotation_writes) {
        const auto path = (root / from_utf8(item.path)).lexically_normal();
        const auto relative = path.lexically_relative(root);
        if (outside(relative) || relative == ".")
            return detail::knowledge_failure(
                Failure::InvalidInput,
                "legacy migration path escapes knowledge write root: " + item.path);
        const auto current = detail::read_optional(path);
        if (current && lapilli::text::sanitize_utf8(*current) != item.content)
            return detail::knowledge_failure(Failure::Conflict,
                                             "legacy migration annotation conflict: " + item.path);
        writes.push_back({to_utf8(path), item.content, {}});
    }
    fs::create_directories(root);
    const auto real_root = fs::canonical(root);
    const auto log = prepare(root, real_root,
                             fs::absolute(from_utf8(input.knowledge_log_path)).lexically_normal());
    if (!log) return Unexpected{log.error()};
    for (const auto& item : writes) {
        const auto checked = prepare(root, real_root, from_utf8(item.path));
        if (!checked) return Unexpected{checked.error()};
    }
    return writes;
}
KnowledgeResult<LegacyMigrationPlan> validate(const Request& input) {
    const auto& request = input.request;
    if (!request.confirm_apply)
        return detail::knowledge_failure(
            Failure::InvalidInput,
            "legacy migration requires confirmApply=true after dry-run review");
    const auto state = detail::read_local_state(input.knowledge_log_path);
    if (!state) return Unexpected{state.error()};
    auto plan =
        plan_legacy_knowledge_migration({input.project, *state, input.scene_manifest,
                                         input.scene_manifest_stale_reasons, input.write_root});
    if (!plan) return Unexpected{plan.error()};
    if (!plan->can_apply || !plan->conflicts.empty())
        return detail::knowledge_failure(Failure::Conflict,
                                         "legacy migration has unresolved conflicts");
    constexpr auto kStaleMessage = "legacy migration source changed after dry-run";
    if (plan->source_fingerprint != request.expected_source_fingerprint)
        return detail::knowledge_failure(Failure::StaleRevision, kStaleMessage);
    if (plan->expected_head != request.expected_head)
        return detail::knowledge_failure(Failure::HeadConflict,
                                         "legacy migration knowledge head conflict");
    const auto latest = inventory_legacy_knowledge(input.project);
    if (!latest) return Unexpected{latest.error()};
    const auto stamp = legacy_inventory_fingerprint(latest->artifacts);
    if (!stamp) return Unexpected{stamp.error()};
    if (*stamp != plan->source_fingerprint)
        return detail::knowledge_failure(Failure::StaleRevision, kStaleMessage);
    return plan;
}
} // namespace

KnowledgeResult<LegacyMigrationApplyResult> apply_legacy_knowledge_migration(
    const LegacyMigrationApplyView& input) noexcept {
    try {
        const auto plan = validate(input);
        if (!plan) return Unexpected{plan.error()};
        const auto writes = prepare_files(input, *plan);
        if (!writes) return Unexpected{writes.error()};
        auto tx = detail::write_approved(*writes, std::string{input.knowledge_log_path},
                                         plan->transaction_draft, plan->expected_head,
                                         detail::WriteMode::Exclusive);
        if (!tx) return Unexpected{tx.error()};
        LegacyMigrationApplyResult result{std::move(*tx), {}};
        for (const auto& item : plan->annotation_writes)
            result.annotation_paths.push_back(item.path);
        return result;
    } catch (const std::exception& ex) {
        return detail::knowledge_failure(KnowledgeError::Io, ex.what());
    }
}
} // namespace anatomia::knowledge
