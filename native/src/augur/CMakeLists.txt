anatomia_add_library(augur plan.cpp)
target_link_libraries(anatomia_augur PRIVATE anatomia_js)
ludiars_cxx_enable_strict_warnings(anatomia_augur)
target_sources(anatomia_augur PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES plan.hpp)
