anatomia_add_test(headers DOMAIN providers LINK anatomia_providers_headers)
anatomia_add_test(clients DOMAIN providers LINK anatomia_cache Lapilli::net)
set_tests_properties(providers.clients PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" providers.headers providers.clients)
