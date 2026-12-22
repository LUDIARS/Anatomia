anatomia_add_test(registry DOMAIN mcp)
set_tests_properties(mcp.registry PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia-mcp>")
add_dependencies(anatomia_test_mcp_registry anatomia-mcp)
