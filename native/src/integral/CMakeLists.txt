anatomia_add_library(integral agent.cpp cache.cpp report_json.cpp report_json.hpp query_json.cpp query_json.hpp request.cpp resolve.cpp run.cpp scene.cpp search.cpp)
target_link_libraries(anatomia_integral PRIVATE anatomia_cache anatomia_dynamic anatomia_records Lapilli::crypto)
target_sources(anatomia_integral PUBLIC FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    agent.hpp
    cache.hpp
    request.hpp
    resolve.hpp
    run.hpp
    scene.hpp
    search.hpp
    types.hpp)
