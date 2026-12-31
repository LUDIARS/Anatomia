anatomia_add_test(headers DOMAIN review LINK anatomia_review_headers)
anatomia_add_test(reports DOMAIN review LINK anatomia_test_context anatomia_domains_authoring
  anatomia_domains_core anatomia_domains_program anatomia_fs anatomia_js)
anatomia_add_test(pr_diff DOMAIN review LINK anatomia_fs anatomia_js)
foreach(name IN ITEMS reports pr_diff)
  target_include_directories(anatomia_test_review_${name} PRIVATE "${PROJECT_SOURCE_DIR}/tests")
  set_tests_properties(review.${name} PROPERTIES
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden"
    ENVIRONMENT "ANATOMIA_VESTIGIUM=0;GIT_CONFIG_GLOBAL=/dev/null;GIT_CONFIG_NOSYSTEM=1"
    ENVIRONMENT_MODIFICATION "ANATOMIA_PLUGIN_DIR=unset:")
endforeach()
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" review.headers review.pr_diff review.reports)
