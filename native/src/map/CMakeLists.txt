anatomia_add_library(map aliases.cpp bundle.cpp content_sources.cpp format.cpp inverted_index.cpp
  project_codes.cpp project_roots.cpp search.cpp source_key.cpp types.cpp detail.hpp)
target_link_libraries(anatomia_map PUBLIC anatomia_supply_headers anatomia_js
  PRIVATE anatomia_fs Lapilli::crypto)
target_sources(anatomia_map PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES aliases.hpp bundle.hpp content_sources.hpp format.hpp inverted_index.hpp
    node_error.hpp project_codes.hpp project_roots.hpp search.hpp sources.hpp types.hpp)
ludiars_cxx_enable_strict_warnings(anatomia_map)
if(LUDIARS_CXX_SANITIZE STREQUAL "asan-ubsan")
  ludiars_cxx_enable_sanitizers(anatomia_map IMPLICIT_CONVERSION UNSIGNED_INTEGER_OVERFLOW)
endif()
