add_library(anatomia_domains_core_headers INTERFACE)
target_link_libraries(anatomia_domains_core_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_domains_core_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    assignment.hpp
    cache.hpp
    card.hpp
    compile.hpp
    regex_source.hpp
    spec_links.hpp
    warnings.hpp
)
