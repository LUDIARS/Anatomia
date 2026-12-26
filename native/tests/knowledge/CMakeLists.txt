anatomia_add_test(headers DOMAIN knowledge LINK anatomia_knowledge_headers)
anatomia_add_test(canonical_json DOMAIN knowledge)
anatomia_add_test(log DOMAIN knowledge)
anatomia_add_test(code_symbol DOMAIN knowledge LINK anatomia_test_context)
anatomia_add_test(artifact_writer DOMAIN knowledge)
anatomia_add_test(interop DOMAIN knowledge)
set(oracle "${PROJECT_SOURCE_DIR}/tests/golden/08")
set_tests_properties(knowledge.canonical_json knowledge.log knowledge.code_symbol
  knowledge.artifact_writer PROPERTIES WORKING_DIRECTORY "${oracle}")
configure_file("${oracle}/transactions.jsonl" "interop/transactions.jsonl" COPYONLY)
set_tests_properties(knowledge.interop PROPERTIES
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/interop")

anatomia_add_test(domain_edit DOMAIN knowledge)
anatomia_add_test(derive DOMAIN knowledge)
anatomia_add_test(entry_reader DOMAIN knowledge)
anatomia_add_test(scene_reader DOMAIN knowledge)
set_tests_properties(knowledge.entry_reader knowledge.scene_reader knowledge.derive knowledge.domain_edit PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/08")
