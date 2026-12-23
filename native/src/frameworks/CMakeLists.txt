add_library(anatomia_frameworks INTERFACE)
target_link_libraries(anatomia_frameworks INTERFACE ludiars_cxx_usage anatomia_types)
target_sources(anatomia_frameworks INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    unity/lifecycle.hpp)
