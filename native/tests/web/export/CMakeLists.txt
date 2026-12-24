anatomia_add_test(headers DOMAIN web_export)
anatomia_add_test(document DOMAIN web_export)
set_tests_properties(web_export.document PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden")
