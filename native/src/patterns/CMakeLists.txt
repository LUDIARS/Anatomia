add_library(anatomia_patterns INTERFACE)
target_link_libraries(anatomia_patterns INTERFACE ludiars_cxx_usage anatomia_types)
target_sources(anatomia_patterns INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    detect.hpp)
