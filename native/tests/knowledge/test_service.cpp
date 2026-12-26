#include "core/analyze.hpp"
#include "derive_cases.hpp"
#include "knowledge/application/service.hpp"
#include "knowledge/persistence.hpp"

namespace anatomia::knowledge {
namespace {
constexpr auto kService =
    "inspect saved scene and entry projections without running project analysis";
LAPILLI_TEST(kService) {
    cases::Directory dir;
    KnowledgeProjectPort port;
    port.project = std::make_shared<project::Project>(cases::demo_project(dir));
    std::size_t calls = 0;
    port.context = [&]() -> KnowledgeResult<std::shared_ptr<const core::AnalysisContext>> {
        ++calls;
        return detail::knowledge_failure(KnowledgeError::Analysis, "no analysis requested");
    };
    port.refresh = port.context;
    port.fingerprint = []() -> KnowledgeResult<std::string> { return std::string{"stamp"}; };
    auto service = KnowledgeApplicationService::create(port).value();
    const auto missing = service.status().value();
    LAPILLI_CHECK(missing.rebuild_required &&
                  missing.scene_projection == KnowledgeStatusReport::SceneProjectionState::Missing);
    LAPILLI_CHECK(!service.domains().state().value().head);
    LAPILLI_CHECK(service.entrypoints().query().value().stale);
    LAPILLI_CHECK(!service.scenes().sync({false, {}}));
    LAPILLI_CHECK(!service.scenes().sync({true, "other"}));
    LAPILLI_CHECK(service.plan_legacy_migration().value().can_apply);
    LAPILLI_CHECK(!service.apply_legacy_migration({}));
    LAPILLI_CHECK_EQ(calls, 0U);
    LAPILLI_CHECK(!service.entrypoints().sync());
    LAPILLI_CHECK(!service.scenes().sync({true, {}}));
    LAPILLI_CHECK_EQ(calls, 2U);
}
} // namespace
} // namespace anatomia::knowledge
