anatomia_add_library(records json_records.cpp)
target_link_libraries(anatomia_records PUBLIC anatomia_js)
target_sources(anatomia_records PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES fields.hpp ../json_records.hpp)
ludiars_cxx_enable_strict_warnings(anatomia_records)
