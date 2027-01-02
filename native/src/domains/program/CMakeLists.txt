add_library(anatomia_domains_program_headers INTERFACE)
target_link_libraries(anatomia_domains_program_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_domains_program_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    classify.hpp
    config.hpp
    deps.hpp
    derive.hpp
    diagnose.hpp
    json.hpp
    layer_paths.hpp
    layer_policy.hpp
    types.hpp
)

anatomia_add_library(domains_program classify.cpp config.cpp deps.cpp derive.cpp diagnose.cpp json.cpp
  layer_paths.cpp layer_policy.cpp support.hpp)
target_link_libraries(anatomia_domains_program PUBLIC anatomia_domains_program_headers
  PRIVATE anatomia_js anatomia_modules anatomia_knowledge_base anatomia_knowledge Lapilli::crypto)
