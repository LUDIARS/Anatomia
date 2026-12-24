anatomia_add_test(headers DOMAIN integral)
anatomia_add_test(search DOMAIN integral LINK anatomia_test_context)
set_tests_properties(integral.search PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden")
