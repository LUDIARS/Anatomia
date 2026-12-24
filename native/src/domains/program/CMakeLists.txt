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
    layer_paths.hpp
    layer_policy.hpp
    types.hpp
)
