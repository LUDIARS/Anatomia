anatomia_add_test(store DOMAIN project LINK anatomia_cache anatomia_spec)
set_property(TEST project.store APPEND PROPERTY LABELS concurrency)
target_include_directories(anatomia_test_project_store PRIVATE "${PROJECT_SOURCE_DIR}/tests")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" project.store)

anatomia_add_test(analysis_desk DOMAIN project)
set_tests_properties(project.analysis_desk PROPERTIES TIMEOUT 180 LABELS "project;concurrency")
target_include_directories(anatomia_test_project_analysis_desk PRIVATE "${PROJECT_SOURCE_DIR}/tests")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" project.analysis_desk)
anatomia_add_test(queries DOMAIN project LINK anatomia_mcp)
target_include_directories(anatomia_test_project_queries PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_dependencies(anatomia_test_project_queries anatomia)
set_tests_properties(project.queries PROPERTIES
  WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia>"
  ENVIRONMENT "ANATOMIA_VESTIGIUM=0"
  ENVIRONMENT_MODIFICATION
    "ANATOMIA_CACHE_REDIS=unset:;ANATOMIA_RESULT_CACHE_REDIS=unset:;ANATOMIA_CACHE_DIR=unset:;ANATOMIA_CACHE_LOG=unset:;ANATOMIA_PLUGIN_DIR=unset:")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" project.queries)

anatomia_add_test(entry DOMAIN project LINK anatomia_web anatomia_routes)
target_include_directories(anatomia_test_project_entry PRIVATE "${PROJECT_SOURCE_DIR}/tests")
add_dependencies(anatomia_test_project_entry anatomia)
set_tests_properties(project.entry PROPERTIES
  WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia>"
  TIMEOUT 300
  ENVIRONMENT "ANATOMIA_VESTIGIUM=0"
  ENVIRONMENT_MODIFICATION
    "ANATOMIA_CACHE_REDIS=unset:;ANATOMIA_RESULT_CACHE_REDIS=unset:;ANATOMIA_CACHE_DIR=unset:;ANATOMIA_CACHE_LOG=unset:;ANATOMIA_PLUGIN_DIR=unset:")
set_property(TEST project.entry APPEND PROPERTY LABELS concurrency)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" project.entry)
