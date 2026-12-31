anatomia_add_test(headers DOMAIN review LINK anatomia_review_headers)
anatomia_add_test(reports DOMAIN review LINK anatomia_test_context anatomia_domains_authoring
  anatomia_domains_core anatomia_domains_program anatomia_fs anatomia_js)
target_include_directories(anatomia_test_review_reports PRIVATE "${PROJECT_SOURCE_DIR}/tests")
set_tests_properties(review.reports PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden"
  ENVIRONMENT "ANATOMIA_VESTIGIUM=0"
  ENVIRONMENT_MODIFICATION "ANATOMIA_PLUGIN_DIR=unset:")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" review.headers review.reports)
