anatomia_add_test(registry DOMAIN mcp)
set_tests_properties(mcp.registry PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia-mcp>")
add_dependencies(anatomia_test_mcp_registry anatomia-mcp)
anatomia_add_test(session DOMAIN mcp)
set_tests_properties(mcp.session PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/10")
