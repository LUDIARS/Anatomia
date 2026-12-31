anatomia_add_library(analysis_records records.cpp records.hpp)
target_link_libraries(anatomia_analysis_records PRIVATE anatomia_records)
anatomia_add_library(core analyze.cpp analysis_phases.hpp detection.cpp linking.cpp sources.cpp)
target_link_libraries(anatomia_core PUBLIC anatomia_graph
  PRIVATE anatomia_analysis_records anatomia_cache anatomia_contracts anatomia_domains_core anatomia_fs anatomia_js
          anatomia_obs anatomia_project_profile anatomia_project_file_cache anatomia_spec)
target_sources(anatomia_core PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES analyze.hpp)
