anatomia_add_test(headers DOMAIN web_export)
anatomia_add_test(document DOMAIN web_export)
set_tests_properties(web_export.document PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden")
anatomia_add_test(structure DOMAIN web_export LINK anatomia_test_context anatomia_dag anatomia_dynamic
  anatomia_frameworks anatomia_modules anatomia_patterns anatomia_screens anatomia_supply)
target_include_directories(anatomia_test_web_export_structure PRIVATE "${PROJECT_SOURCE_DIR}/tests")
set_tests_properties(web_export.structure PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/..")
