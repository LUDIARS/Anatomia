anatomia_add_test(headers DOMAIN modules)
anatomia_add_test(cohesion DOMAIN modules LINK anatomia_test_context)
set_tests_properties(modules.cohesion PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden")
