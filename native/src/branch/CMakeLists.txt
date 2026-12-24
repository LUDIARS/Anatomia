add_library(anatomia_branch_headers INTERFACE)
target_link_libraries(anatomia_branch_headers INTERFACE
  ludiars_cxx_usage anatomia_types)
target_sources(anatomia_branch_headers INTERFACE
  FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    diff.hpp
    error.hpp
    git.hpp
)
