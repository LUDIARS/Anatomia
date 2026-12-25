anatomia_add_test(request_usage DOMAIN obs)
anatomia_add_test(request_usage_report DOMAIN obs)
anatomia_add_test(vestigium DOMAIN obs)
set_tests_properties(obs.request_usage obs.request_usage_report obs.vestigium
  PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}")
set_property(TEST obs.vestigium APPEND PROPERTY LABELS concurrency)
anatomia_add_test(contracts DOMAIN obs LINK anatomia_contracts)
set_tests_properties(obs.contracts PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/01")
