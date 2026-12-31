anatomia_add_library(patterns detect.cpp evidence.cpp graph.cpp json.cpp scan.hpp)
target_link_libraries(anatomia_patterns PRIVATE anatomia_frameworks)
target_sources(anatomia_patterns PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    detect.hpp
    json.hpp)
