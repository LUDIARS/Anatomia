anatomia_add_test(registry DOMAIN cli)
set_tests_properties(cli.registry PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:anatomia>")
add_dependencies(anatomia_test_cli_registry anatomia)
anatomia_add_test(types DOMAIN cli)
