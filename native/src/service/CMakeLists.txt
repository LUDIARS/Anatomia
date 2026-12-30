anatomia_add_library(service link.cpp services.cpp settings.cpp)
target_link_libraries(anatomia_service PUBLIC Celeritas::celeritas portus::portus)
ludiars_cxx_enable_strict_warnings(anatomia_service)
target_sources(anatomia_service PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES link.hpp services.hpp settings.hpp)
