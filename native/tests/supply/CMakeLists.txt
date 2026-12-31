anatomia_add_test(headers DOMAIN supply LINK anatomia_supply_headers)
anatomia_add_test(metrics DOMAIN supply LINK anatomia_test_context Lapilli::crypto)
anatomia_add_test(context_inputs DOMAIN supply LINK anatomia_test_context anatomia_cache)
set_tests_properties(supply.metrics supply.context_inputs
  PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}"
  supply.headers supply.metrics supply.context_inputs)
