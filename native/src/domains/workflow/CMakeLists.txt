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
    json.hpp
    keyed_mutex.hpp
    mutation.hpp
    orphan_proposals.hpp
    spec_store.hpp
)

anatomia_add_library(domains_workflow file_rollback.cpp keyed_mutex.cpp support.hpp gate_state.cpp json.cpp gate_a_approval.cpp orphan_proposals.cpp spec_store.cpp apply_approved.cpp)
target_link_libraries(anatomia_domains_workflow PUBLIC anatomia_domains_workflow_headers PRIVATE anatomia_cache anatomia_domains_discovery anatomia_domains_retune anatomia_js anatomia_domains_authoring Lapilli::crypto)
