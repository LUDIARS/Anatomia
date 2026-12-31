anatomia_add_library(screens declarations.cpp composition.cpp detect.cpp json.cpp scan.hpp)
target_link_libraries(anatomia_screens PRIVATE anatomia_frameworks)
target_sources(anatomia_screens PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    detect.hpp
    json.hpp
    types.hpp)
