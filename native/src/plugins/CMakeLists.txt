anatomia_add_library(plugins loader.cpp)
target_sources(anatomia_plugins PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES loader.hpp)
