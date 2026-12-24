add_library(anatomia_knowledge_base_headers INTERFACE)
target_link_libraries(anatomia_knowledge_base_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_knowledge_base_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    identity.hpp
    okf_types.hpp
    write_root.hpp
)
