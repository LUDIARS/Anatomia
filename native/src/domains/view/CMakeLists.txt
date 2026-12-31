anatomia_add_library(domains_view domain_view_payload.cpp view.cpp view_graph.cpp view_modules.cpp)
target_link_libraries(anatomia_domains_view PUBLIC anatomia_core anatomia_modules
  PRIVATE anatomia_js anatomia_domains_core)
ludiars_cxx_enable_strict_warnings(anatomia_domains_view)
target_sources(anatomia_domains_view PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES domain_view_payload.hpp view.hpp view_graph.hpp view_modules.hpp)
