anatomia_add_library(cost aggregate.cpp feed.cpp)
target_sources(anatomia_cost PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES aggregate.hpp feed.hpp)
