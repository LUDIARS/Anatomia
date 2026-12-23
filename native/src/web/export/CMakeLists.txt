add_library(anatomia_web_export INTERFACE)
target_link_libraries(anatomia_web_export INTERFACE ludiars_cxx_usage anatomia_types anatomia_entrypoints)
target_sources(anatomia_web_export INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    entrypoint_vis.hpp
    export.hpp
    vis_data.hpp)
