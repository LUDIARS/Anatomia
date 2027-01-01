anatomia_add_test(headers DOMAIN branch LINK anatomia_branch_headers)
anatomia_add_test(diff DOMAIN branch LINK anatomia_fs anatomia_js)
target_include_directories(anatomia_test_branch_diff PRIVATE "${PROJECT_SOURCE_DIR}/tests")
set_tests_properties(branch.diff PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden"
  ENVIRONMENT "ANATOMIA_VESTIGIUM=0;GIT_CONFIG_GLOBAL=/dev/null;GIT_CONFIG_NOSYSTEM=1")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" branch.headers branch.diff)
