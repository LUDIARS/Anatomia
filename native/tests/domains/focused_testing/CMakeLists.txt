anatomia_add_test(facts DOMAIN domains_focused_testing LINK anatomia_core)
configure_file("${PROJECT_SOURCE_DIR}/tests/golden/04/focused.json" focused.json COPYONLY)
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" domains_focused_testing.facts)
