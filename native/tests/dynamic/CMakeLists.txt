anatomia_add_test(headers DOMAIN dynamic)
anatomia_add_fuzz_corpus(dynamic trace_event)
anatomia_add_test(protocol DOMAIN dynamic)
set_tests_properties(dynamic.protocol PROPERTIES WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden")
anatomia_add_test(inject DOMAIN dynamic LINK anatomia_test_context)
anatomia_add_test(ingest DOMAIN dynamic LINK anatomia_test_context)
set_tests_properties(dynamic.inject dynamic.ingest PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden")
