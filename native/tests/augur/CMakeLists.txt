anatomia_add_test(plan DOMAIN augur LINK anatomia_augur anatomia_fs)
target_include_directories(anatomia_test_augur_plan PRIVATE "${PROJECT_SOURCE_DIR}/tests")
set_tests_properties(augur.plan PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/10")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" augur.plan)
