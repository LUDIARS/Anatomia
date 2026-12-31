anatomia_add_library(modules build.cpp cohesion.cpp evaluate.cpp json.cpp)

target_sources(anatomia_modules PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    build.hpp
    cohesion.hpp
    evaluate.hpp
    json.hpp
    types.hpp)
