add_library(anatomia_domains_workflow_headers INTERFACE)
target_link_libraries(anatomia_domains_workflow_headers INTERFACE
  ludiars_cxx_usage anatomia_types anatomia_domains_authoring_headers)
target_sources(anatomia_domains_workflow_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    apply_approved.hpp
    error.hpp
    file_rollback.hpp
    gate_a_approval.hpp
    gate_state.hpp
    keyed_mutex.hpp
    orphan_proposals.hpp
    spec_store.hpp
)
