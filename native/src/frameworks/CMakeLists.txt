anatomia_add_library(frameworks unity/lifecycle.cpp)

target_sources(anatomia_frameworks PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    unity/lifecycle.hpp)
