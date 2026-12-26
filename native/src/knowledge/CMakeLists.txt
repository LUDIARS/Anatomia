add_library(anatomia_knowledge_headers INTERFACE)
target_link_libraries(anatomia_knowledge_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_knowledge_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    application/domain_application.hpp
    application/entrypoint_application.hpp
    application/manager_port.hpp
    application/port.hpp
    application/scene_application.hpp
    application/service.hpp
    artifact_writer.hpp
    canonical_json.hpp
    code_symbol.hpp
    domain/assignments.hpp
    domain/domain_okf.hpp
    domain/drift.hpp
    domain/gate_a.hpp
    domain/gate_b.hpp
    domain/gate_c.hpp
    domain/hierarchy.hpp
    domain/organization_view.hpp
    domain/relation_types.hpp
    domain/review_notes.hpp
    domain/spec_proposals.hpp
    domain/types.hpp
    domain/ux_critical.hpp
    domain_correspondence/derive.hpp
    domain_correspondence/types.hpp
    entrypoint/derive.hpp
    entrypoint/projection.hpp
    entrypoint/sync.hpp
    entrypoint/types.hpp
    error.hpp
    log.hpp
    migration/apply.hpp
    migration/inventory.hpp
    migration/plan.hpp
    migration/types.hpp
    refactoring_tasks.hpp
    scene/derive.hpp
    scene/inventory.hpp
    scene/projection.hpp
    scene/sync.hpp
    scene/types.hpp
    types.hpp
)

anatomia_add_library(knowledge
  artifact_writer.cpp canonical_json.cpp code_symbol.cpp generation.cpp generation.hpp
  log.cpp log_graph.cpp log_record.cpp log_record.hpp persistence.cpp persistence.hpp
  symbol_metadata.cpp)
target_link_libraries(anatomia_knowledge PUBLIC anatomia_knowledge_headers
  PRIVATE Lapilli::crypto anatomia_js anatomia_knowledge_base)
