add_library(anatomia_domains_authoring_headers INTERFACE)
target_link_libraries(anatomia_domains_authoring_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_domains_authoring_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    draft.hpp
    error.hpp
    json.hpp
    reconcile.hpp
    store.hpp
    suggest.hpp
    types.hpp
)

anatomia_add_library(domains_authoring document.cpp document.hpp reconcile.cpp store.cpp draft.cpp json.cpp suggest.cpp)
target_link_libraries(anatomia_domains_authoring PUBLIC anatomia_domains_authoring_headers
  PRIVATE anatomia_cache anatomia_js anatomia_domains_core Lapilli::crypto)
