anatomia_add_test(registry DOMAIN mcp)
target_compile_definitions(anatomia_test_mcp_registry PRIVATE ANATOMIA_MCP_EXE="$<TARGET_FILE:anatomia-mcp>")
add_dependencies(anatomia_test_mcp_registry anatomia-mcp)
