anatomia_add_test(headers DOMAIN knowledge LINK anatomia_knowledge_headers)

anatomia_add_test(domain_edit DOMAIN knowledge)
anatomia_add_test(derive DOMAIN knowledge)
anatomia_add_test(entry_reader DOMAIN knowledge)
anatomia_add_test(scene_reader DOMAIN knowledge)
set_tests_properties(knowledge.entry_reader knowledge.scene_reader knowledge.derive knowledge.domain_edit PROPERTIES
  WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}/tests/golden/08")
