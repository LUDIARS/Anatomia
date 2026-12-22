anatomia_add_test(registry DOMAIN cli)
target_compile_definitions(anatomia_test_cli_registry PRIVATE ANATOMIA_CLI_EXE="$<TARGET_FILE:anatomia>")
add_dependencies(anatomia_test_cli_registry anatomia)
anatomia_add_test(types DOMAIN cli)
