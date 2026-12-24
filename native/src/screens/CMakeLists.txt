add_library(anatomia_screens INTERFACE)
target_link_libraries(anatomia_screens INTERFACE ludiars_cxx_usage anatomia_types)
target_sources(anatomia_screens INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    detect.hpp
    types.hpp)
