add_library(anatomia_scenes_headers INTERFACE)
target_link_libraries(anatomia_scenes_headers INTERFACE
  ludiars_cxx_usage anatomia_types anatomia_knowledge_headers)
target_sources(anatomia_scenes_headers INTERFACE FILE_SET HEADERS
  BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES
    canonical.hpp
    derive.hpp
    error.hpp
    from_screens.hpp
    json.hpp
    store.hpp
)

anatomia_add_library(scenes derive.cpp canonical.cpp from_screens.cpp store.cpp json.cpp)
target_link_libraries(anatomia_scenes PUBLIC anatomia_scenes_headers PRIVATE anatomia_js anatomia_integral anatomia_graph anatomia_domains_core
  anatomia_knowledge)
