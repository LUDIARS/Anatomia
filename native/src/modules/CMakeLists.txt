add_library(anatomia_modules INTERFACE)
target_link_libraries(anatomia_modules INTERFACE ludiars_cxx_usage anatomia_types)
target_sources(anatomia_modules INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    build.hpp
    cohesion.hpp
    evaluate.hpp
    types.hpp)
