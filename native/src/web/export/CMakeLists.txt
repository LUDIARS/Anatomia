anatomia_add_library(web_export entrypoint_vis.cpp export.cpp payload.cpp document.cpp document.hpp styles.cpp vis_data.cpp build.cpp projection.hpp)
target_link_libraries(anatomia_web_export PUBLIC anatomia_entrypoints)
target_sources(anatomia_web_export PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    entrypoint_vis.hpp
    export.hpp
    vis_data.hpp)
