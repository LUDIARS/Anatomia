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
    entrypoint/project_reader.hpp
    entrypoint/projection.hpp
    entrypoint/sync.hpp
    entrypoint/types.hpp
    error.hpp
    json.hpp
    log.hpp
    migration/apply.hpp
    migration/inventory.hpp
    migration/plan.hpp
    migration/types.hpp
    refactoring_tasks.hpp
    requests.hpp
    scene/derive.hpp
    scene/inventory.hpp
    scene/project_reader.hpp
    scene/projection.hpp
    scene/reader.hpp
    scene/sync.hpp
    scene/types.hpp
    types.hpp
)

anatomia_add_library(knowledge
  artifact_writer.cpp canonical_json.cpp code_symbol.cpp generation.cpp generation.hpp
  log.cpp log_graph.cpp log_record.cpp log_record.hpp persistence.cpp persistence.hpp
  symbol_metadata.cpp json.cpp requests.cpp)
target_link_libraries(anatomia_knowledge PUBLIC anatomia_knowledge_headers
  PRIVATE Lapilli::crypto anatomia_js anatomia_knowledge_base)
# Batch 3 extends the existing knowledge implementation from cpp/08-log.
target_sources(anatomia_knowledge PRIVATE
  application/domain_application.cpp application/manager_port.cpp application/service.cpp
  application/entrypoint_application.cpp application/scene_application.cpp refactoring_tasks.cpp
  migration/apply.cpp migration/inventory.cpp migration/plan.cpp
  domain_correspondence/derive.cpp
  domain/gates.cpp domain/gates.hpp domain/gate_a.cpp domain/gate_b.cpp domain/gate_c.cpp
  domain/organization_view.cpp domain/spec_proposals.cpp
  domain/assignments.cpp domain/drift.cpp domain/relation_types.cpp domain/ux_critical.cpp
  sync.cpp sync.hpp scene/sync.cpp entrypoint/sync.cpp
  domain/hierarchy.cpp domain/domain_okf.cpp domain/review_notes.cpp projection_text.cpp projection_text.hpp
  manifest.cpp manifest.hpp derived.cpp derived.hpp
  scene/derive.cpp scene/inventory.cpp scene/relationships.cpp scene/relationships.hpp
  inspection.cpp inspection.hpp project_inspection.cpp projection_source.cpp entrypoint/inspection.cpp
  entrypoint/derive.cpp entrypoint/project_reader.cpp scene/project_reader.cpp scene/projection.cpp
  entrypoint/manifest.cpp entrypoint/projection.cpp
  scene/annotations.cpp scene/manifest.cpp scene/reader.cpp)
target_link_libraries(anatomia_knowledge PRIVATE anatomia_project anatomia_graph anatomia_screens anatomia_domains_authoring anatomia_entrypoints anatomia_domains_workflow)
