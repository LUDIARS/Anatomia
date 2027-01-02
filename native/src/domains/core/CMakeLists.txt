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

target_sources(anatomia_domains_core_headers INTERFACE FILE_SET HEADERS FILES provider.hpp)
anatomia_add_library(domains_core
  assignment.cpp cache.cpp card.cpp compile.cpp detect.cpp engine.cpp matcher.cpp ontology.cpp
  parameters.hpp paths.hpp predicate.cpp presets.cpp provider.cpp regex_source.cpp spec_links.cpp template.cpp warnings.cpp)
target_link_libraries(anatomia_domains_core PRIVATE anatomia_cache anatomia_dag anatomia_js anatomia_records
  Lapilli::crypto)
