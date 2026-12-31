anatomia_add_test(orphans DOMAIN domains_discovery LINK anatomia_core anatomia_fs)
target_include_directories(anatomia_test_domains_discovery_orphans PRIVATE "${PROJECT_SOURCE_DIR}/tests")
set_tests_properties(domains_discovery.orphans PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/10")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" domains_discovery.orphans)
