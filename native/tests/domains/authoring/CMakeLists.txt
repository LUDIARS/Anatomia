anatomia_add_test(headers DOMAIN domains_authoring LINK anatomia_domains_authoring_headers)
anatomia_add_test(edit DOMAIN domains_authoring LINK anatomia_cache)
set_tests_properties(domains_authoring.edit PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/08")
