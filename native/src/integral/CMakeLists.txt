add_library(anatomia_integral INTERFACE)
target_link_libraries(anatomia_integral INTERFACE ludiars_cxx_usage anatomia_types)
target_sources(anatomia_integral INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    agent.hpp
    cache.hpp
    resolve.hpp
    run.hpp
    scene.hpp
    search.hpp
    types.hpp)
