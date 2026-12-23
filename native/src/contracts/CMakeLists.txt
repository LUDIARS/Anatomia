anatomia_add_library(contracts checks.cpp runtime.cpp)
target_link_libraries(anatomia_contracts PRIVATE anatomia_obs)
target_sources(anatomia_contracts PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES checks.hpp runtime.hpp)
