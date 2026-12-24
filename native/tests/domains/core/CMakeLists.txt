anatomia_add_test(public_contract DOMAIN domains LINK anatomia_types)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" domains.public_contract)
anatomia_add_test(headers DOMAIN domains_core LINK anatomia_domains_core_headers)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" domains_core.headers)
