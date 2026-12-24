anatomia_add_test(headers DOMAIN entrypoints)
anatomia_add_test(definition DOMAIN entrypoints)
set_tests_properties(entrypoints.definition PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden")
