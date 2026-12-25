anatomia_add_library(obs request_usage.cpp request_usage_report.cpp vestigium.cpp)
target_sources(anatomia_obs PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES mutex.hpp request_usage.hpp request_usage_report.hpp utc.hpp
    vestigium.hpp)
