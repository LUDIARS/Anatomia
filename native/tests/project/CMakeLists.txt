anatomia_add_test(store DOMAIN project LINK anatomia_cache anatomia_spec)
set_property(TEST project.store APPEND PROPERTY LABELS concurrency)
target_include_directories(anatomia_test_project_store PRIVATE "${PROJECT_SOURCE_DIR}/tests")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" project.store)
