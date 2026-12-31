add_library(anatomia_branch_headers INTERFACE)
target_link_libraries(anatomia_branch_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_branch_headers INTERFACE
  FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    diff.hpp
    error.hpp
    git.hpp
    json.hpp
)

anatomia_add_library(branch diff.cpp error.cpp git.cpp json.cpp)
target_link_libraries(anatomia_branch PUBLIC anatomia_branch_headers anatomia_core
  PRIVATE anatomia_dag anatomia_fs anatomia_js)
ludiars_cxx_enable_strict_warnings(anatomia_branch)
