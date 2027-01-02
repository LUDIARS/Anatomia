anatomia_add_test(headers DOMAIN supply LINK anatomia_supply_headers)
anatomia_add_test(metrics DOMAIN supply LINK anatomia_test_context Lapilli::crypto)
anatomia_add_test(context_inputs DOMAIN supply LINK anatomia_test_context anatomia_cache)
anatomia_add_test(verify DOMAIN supply
  LINK anatomia_test_context anatomia_harness anatomia_records anatomia_cache anatomia_providers)
anatomia_add_test(plan DOMAIN supply LINK anatomia_plan anatomia_core anatomia_domains_program anatomia_fs)
anatomia_add_test(plan_store DOMAIN supply LINK anatomia_plan anatomia_core anatomia_fs)
set_tests_properties(supply.metrics supply.context_inputs supply.verify supply.plan supply.plan_store
  PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests")
anatomia_require_tests("${CMAKE_CURRENT_SOURCE_DIR}" supply.headers supply.metrics
  supply.context_inputs supply.verify supply.plan supply.plan_store)
