anatomia_add_library(domains_discovery investigate_orphans.cpp json.cpp)
target_link_libraries(anatomia_domains_discovery
  PRIVATE anatomia_core anatomia_domains_core anatomia_js anatomia_modules Lapilli::crypto)
ludiars_cxx_enable_strict_warnings(anatomia_domains_discovery)
target_sources(anatomia_domains_discovery PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src" FILES investigate_orphans.hpp json.hpp)
