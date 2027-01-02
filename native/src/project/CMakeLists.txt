anatomia_add_library(project_profile profile.cpp paths.hpp)
target_link_libraries(anatomia_project_profile PRIVATE anatomia_fs anatomia_js)
target_sources(anatomia_project_profile PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES profile.hpp detect_profile.hpp)

anatomia_add_library(project_file_cache file_cache.cpp)
target_link_libraries(anatomia_project_file_cache PRIVATE anatomia_analysis_records anatomia_dag anatomia_js)
target_sources(anatomia_project_file_cache PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES file_cache.hpp)

anatomia_add_library(project registry.cpp store.cpp fingerprint.cpp cache.cpp manager.cpp
  analysis_desk.cpp config_paths.cpp config_paths.hpp job_queue.cpp map_sources.cpp model.cpp model.hpp
  query.cpp query.hpp query_adapters.hpp)
target_link_libraries(anatomia_project PUBLIC anatomia_core anatomia_map anatomia_project_file_cache anatomia_cache
  PRIVATE anatomia_fs anatomia_js anatomia_spec anatomia_dag anatomia_obs
    anatomia_knowledge_base anatomia_domains_authoring anatomia_domains_core anatomia_providers)
target_sources(anatomia_project PUBLIC FILE_SET HEADERS BASE_DIRS "${PROJECT_SOURCE_DIR}/src"
  FILES analysis_desk.hpp job_queue.hpp types.hpp manager.hpp map_sources.hpp registry.hpp
    store.hpp fingerprint.hpp cache.hpp)
