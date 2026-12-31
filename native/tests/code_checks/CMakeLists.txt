anatomia_add_test(headers DOMAIN code_checks LINK anatomia_code_checks_headers)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" code_checks.headers)

anatomia_add_test(rules DOMAIN code_checks)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" code_checks.rules)
configure_file("${PROJECT_SOURCE_DIR}/tests/golden/04/main-sync.json" "main-sync.json" COPYONLY)
